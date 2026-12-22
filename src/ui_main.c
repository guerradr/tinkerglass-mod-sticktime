/* sticktime_ui: the Tinkergarten front end of StickTime.
 *
 * Opens a full-screen tg_ui app (tg_ui_open/tg_ui_close take and release the display lease),
 * starts the GPL sticktime_sim child program next to this binary, shows the RGB565 frames it
 * publishes in the run dir's frame file (frame_abi.h), forwards the goggle buttons over the key
 * socket, and overlays the RC link state (FAILSAFE / waiting for RC).
 *
 * This program is AGPL-3.0-or-later (it uses the Tinkergarten UI toolkit). It never links or
 * includes any sticktime-pi code; the ABI header frame_abi.h is a plain data-layout definition.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif

#include "frame_abi.h"
#include "tg_ui.h"
#include "tgc.h"

/* vendored toolkit extension (vendor/tgkit/ui.c, see PROVENANCE.md): present a small RGB565
 * frame straight into the video plane without the 1920x1080 BGRA canvas */
int tg_ui_present_rgb565(tg_ui *ui, const uint16_t *src, int w, int h);

#define OUT_W TG_UI_W
#define OUT_H TG_UI_H

typedef struct {
    int fd;
    uint8_t *map;
    size_t len;
    uint32_t last_seq;
    int w, h;
    int sx, sy;               /* integer output scale (OUT_W/w, OUT_H/h), 0 = use the LUTs */
    uint16_t xlut[OUT_W];
    uint16_t ylut[OUT_H];
    bool lut_ready;
} frame_view_t;

static uint32_t g_lut[65536];

static void lut_init(void) {
    for (uint32_t i = 0; i < 65536; i++) {
        uint32_t r = (i >> 11) & 31, g = (i >> 5) & 63, b = i & 31;
        uint32_t rr = (r << 3) | (r >> 2), gg = (g << 2) | (g >> 4), bb = (b << 3) | (b >> 2);
        g_lut[i] = 0xFF000000u | (rr << 16) | (gg << 8) | bb;
    }
}

static void run_dir_path(char *out, size_t n) {
    const char *rd = getenv("TG_RUN_DIR");
    if (rd && *rd) {
        snprintf(out, n, "%s", rd);
        return;
    }
    const char *root = getenv("TG_RUN_ROOT");
    if (!root || !*root) root = ".";
    snprintf(out, n, "%s/" ST_RUN_ID, root);
}

static void exe_dir(char *out, size_t n) {
    char buf[1024];
    ssize_t r = readlink("/proc/self/exe", buf, sizeof buf - 1);
    if (r > 0) {
        buf[r] = 0;
    } else {
        snprintf(buf, sizeof buf, "%s", "");
    }
    char *slash = strrchr(buf, '/');
    if (slash) *slash = 0;
    else snprintf(buf, sizeof buf, ".");
    snprintf(out, n, "%s", buf);
}

static void frame_close(frame_view_t *f) {
    if (f->map) munmap(f->map, f->len);
    if (f->fd >= 0) close(f->fd);
    memset(f, 0, sizeof *f);
    f->fd = -1;
}

static bool frame_open(frame_view_t *f, const char *run_dir) {
    char path[1024];
    snprintf(path, sizeof path, "%s/" ST_FRAME_NAME, run_dir);
    int fd = open(path, O_RDONLY);
    if (fd < 0) return false;
    struct stat st;
    if (fstat(fd, &st) != 0 || st.st_size < (off_t)ST_FRAME_HDR_BYTES) {
        close(fd);
        return false;
    }
    void *m = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_SHARED, fd, 0);
    if (m == MAP_FAILED) {
        close(fd);
        return false;
    }
    f->fd = fd;
    f->map = m;
    f->len = (size_t)st.st_size;
    f->last_seq = 0;
    f->w = f->h = 0;
    f->lut_ready = false;
    return true;
}

/* Validate the header and take the next frame (no pixels copied): true with *flags_out and
 * *seq_out when a new valid frame is in the mapping; f->w / f->h and the maps are set. */
static bool frame_take(frame_view_t *f, uint32_t *flags_out, uint32_t *seq_out) {
    if (!f->map || f->len < ST_FRAME_HDR_BYTES) return false;
    const st_frame_hdr *hd = (const st_frame_hdr *)f->map;
    if (__atomic_load_n(&hd->magic, __ATOMIC_ACQUIRE) != ST_FRAME_MAGIC) return false;
    if (hd->version != ST_FRAME_VERSION || hd->format != ST_FRAME_FORMAT_RGB565) return false;
    uint32_t seq = __atomic_load_n(&hd->seq, __ATOMIC_ACQUIRE);
    if (seq == 0 || seq == f->last_seq) return false;
    uint32_t w = hd->width, h = hd->height;
    if (w < 16 || h < 16 || w > 4096 || h > 4096) return false;
    size_t need = (size_t)ST_FRAME_HDR_BYTES + (size_t)w * (size_t)h * 2u;
    if (f->len < need) return false;
    if (!f->lut_ready || f->w != (int)w || f->h != (int)h) {
        for (int i = 0; i < OUT_W; i++) f->xlut[i] = (uint16_t)((uint64_t)i * w / OUT_W);
        for (int i = 0; i < OUT_H; i++) f->ylut[i] = (uint16_t)((uint64_t)i * h / OUT_H);
        f->w = (int)w;
        f->h = (int)h;
        f->sx = (OUT_W % w == 0) ? OUT_W / (int)w : 0;
        f->sy = (OUT_H % h == 0) ? OUT_H / (int)h : 0;
        if (!f->sx || !f->sy) { f->sx = f->sy = 0; }
        f->lut_ready = true;
    }
    f->last_seq = seq;
    *flags_out = hd->flags;
    *seq_out = seq;
    return true;
}

static const uint16_t *frame_pixels(const frame_view_t *f) {
    return (const uint16_t *)(f->map + ST_FRAME_HDR_BYTES);
}

/* RGB565 -> the 1920x1080 BGRA canvas (overlay banner states and host dumps). */
static void frame_blit_canvas(const frame_view_t *f, uint32_t *px) {
    const uint16_t *src = frame_pixels(f);
    const int w = f->w;
    if (f->sx > 0 && f->sy > 0) {
        /* exact integer upscale (e.g. 640x360 -> 1920x1080 at 3x3): one LUT lookup per source
         * pixel, the horizontal copies written together and the extra rows memcpy'd */
        const int sx = f->sx, sy = f->sy;
        for (int y = 0; y < f->h; y++) {
            const uint16_t *srow = src + (size_t)y * w;
            uint32_t *d0 = px + (size_t)(y * sy) * OUT_W;
            if (sx == 1) {
                for (int x = 0; x < OUT_W; x++) d0[x] = g_lut[srow[x]];
            } else if (sx == 2) {
                for (int x = 0; x < w; x++) {
                    uint32_t v = g_lut[srow[x]];
                    uint64_t pair = (uint64_t)v | ((uint64_t)v << 32);
                    memcpy(d0 + 2 * x, &pair, 8);
                }
            } else if (sx == 3) {
                for (int x = 0; x < w; x++) {
                    uint32_t v = g_lut[srow[x]];
                    d0[3 * x] = v;
                    d0[3 * x + 1] = v;
                    d0[3 * x + 2] = v;
                }
            } else {
                for (int x = 0; x < w; x++) {
                    uint32_t v = g_lut[srow[x]];
                    uint32_t *d = d0 + x * sx;
                    for (int k = 0; k < sx; k++) d[k] = v;
                }
            }
            for (int r = 1; r < sy; r++)
                memcpy(px + (size_t)(y * sy + r) * OUT_W, d0, (size_t)OUT_W * 4);
        }
    } else {
        for (int y = 0; y < OUT_H; y++) {
            const uint16_t *srow = src + (size_t)f->ylut[y] * w;
            uint32_t *drow = px + (size_t)y * OUT_W;
            for (int x = 0; x < OUT_W; x++) drow[x] = g_lut[srow[f->xlut[x]]];
        }
    }
}

static void overlay_banner(tg_ui *ui, const char *title, const char *sub, uint32_t bg) {
    int tw = tg_ui_text_width(ui, TG_FONT_TITLE, title);
    int w = tw + 96;
    if (w < 420) w = 420;
    int x = (OUT_W - w) / 2;
    int y = 28;
    int h = sub && *sub ? 140 : 92;
    tg_ui_rect(ui, x, y, w, h, 20, bg);
    tg_ui_outline(ui, x, y, w, h, 20, 3, 0xFFFFFFFFu);
    tg_ui_text(ui, TG_FONT_TITLE, (OUT_W - tw) / 2, y + 18, title, 0xFFFFFFFFu);
    if (sub && *sub) {
        int sw = tg_ui_text_width(ui, TG_FONT_BODY, sub);
        tg_ui_text(ui, TG_FONT_BODY, (OUT_W - sw) / 2, y + 84, sub, 0xFFFFFFFFu);
    }
}

static void draw_message(tg_ui *ui, uint32_t *px, const char *title, const char *text) {
    (void)px;
    tg_ui_gradient(ui, 0xFF071216u, 0xFF0D1B20u);
    int tw = tg_ui_text_width(ui, TG_FONT_TITLE, title);
    tg_ui_text(ui, TG_FONT_TITLE, (OUT_W - tw) / 2, OUT_H / 2 - 70, title, 0xFFE8F1F1u);
    int mw = tg_ui_text_width(ui, TG_FONT_BODY, text);
    tg_ui_text(ui, TG_FONT_BODY, (OUT_W - mw) / 2, OUT_H / 2 + 10, text, 0xFF93A7ABu);
    tg_ui_present(ui);
}

/* ---- key socket to sticktime_sim ------------------------------------------------------- */

static int key_connect(const char *run_dir) {
    char path[1024];
    snprintf(path, sizeof path, "%s/" ST_KEYS_NAME, run_dir);
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    struct sockaddr_un a;
    memset(&a, 0, sizeof a);
    a.sun_family = AF_UNIX;
    if (strlen(path) >= sizeof a.sun_path) {
        close(fd);
        return -1;
    }
    strncpy(a.sun_path, path, sizeof a.sun_path - 1);
    if (connect(fd, (struct sockaddr *)&a, sizeof a) != 0) {
        close(fd);
        return -1;
    }
    int fl = fcntl(fd, F_GETFL, 0);
    if (fl >= 0) fcntl(fd, F_SETFL, fl | O_NONBLOCK);
    return fd;
}

static void key_send(int *fd, const char *run_dir, char b, int64_t *retry_at, int64_t now_ms) {
    if (*fd < 0) {
        if (now_ms < *retry_at) return;
        *retry_at = now_ms + 200;
        *fd = key_connect(run_dir);
        if (*fd < 0) return;
    }
    ssize_t n = send(*fd, &b, 1, 0);
    if (n != 1 && errno != EAGAIN && errno != EWOULDBLOCK) {
        close(*fd);
        *fd = -1;
    }
}

static int64_t mono_ms(void) { return tgc_mono_ms(); }
static int64_t mono_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000 + ts.tv_nsec / 1000;
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    char run_dir[1024], dir[1024], sim[1200];
    run_dir_path(run_dir, sizeof run_dir);
    if (mkdir(run_dir, 0755) != 0 && errno != EEXIST) { /* sim reports the real error */ }
    exe_dir(dir, sizeof dir);
    snprintf(sim, sizeof sim, "%s/sticktime_sim", dir);
    lut_init();

    /* start the simulator */
    pid_t pid = fork();
    if (pid == 0) {
        unsetenv("LD_PRELOAD");
#ifdef __linux__
        prctl(PR_SET_PDEATHSIG, SIGTERM);
#endif
        execl(sim, "sticktime_sim", "--base", run_dir, "--video", "tg", "--size", "640x360", (char *)NULL);
        _exit(127);
    }
    if (pid < 0) {
        tgc_log('E', "sticktime", "fork failed: %s", strerror(errno));
        return 1;
    }
    tgc_log('I', "sticktime", "started sticktime_sim pid %d (%s, base %s)", (int)pid, sim, run_dir);

    tg_ui *ui = tg_ui_open("sticktime");
    if (!ui) {
        kill(pid, SIGTERM);
        waitpid(pid, NULL, 0);
        return 1;
    }
    tg_ui_key_sounds(ui);
    uint32_t *px = tg_ui_pixels(ui);

    frame_view_t fv;
    memset(&fv, 0, sizeof fv);
    fv.fd = -1;
    int key_fd = -1;
    int64_t key_retry_at = 0;
    int64_t frame_retry_at = 0;
    bool have_frame = false;
    bool sim_dead = false;
    int64_t last_redraw_ms = 0;
    uint32_t last_flags = 0;
#ifdef TG_HOST
    /* host tests: limit the PPM dumps and the run time */
    const char *snap_s = getenv("STICKTIME_UI_SNAPSHOT_MS");
    const char *run_s = getenv("STICKTIME_UI_RUN_MS");
    int64_t snap_every = snap_s ? atoll(snap_s) : 0;
    int64_t stop_at = run_s ? mono_ms() + atoll(run_s) : 0;
    int64_t last_present_ms = 0;
    bool have_presented = false;
#endif

    draw_message(ui, px, "StickTime", "Starting...");

    int64_t stat_at = mono_ms();
    int64_t blit_us = 0, present_us = 0;
    int stat_presented = 0, stat_new = 0;

    for (;;) {
#ifndef TG_HOST
        /* the fast path does not touch the canvas; when `tg dev snap` asks for a screenshot,
         * refresh the canvas from the current frame so the capture shows the game */
        if (fv.map && fv.lut_ready) {
            char req[TGC_PATH_MAX];
            tgc_join(req, sizeof req, TG_PATH_RUN, TG_FILE_SCREENCAP_REQ);
            if (access(req, F_OK) == 0) frame_blit_canvas(&fv, px);
        }
#endif
        /* A short key poll, not a frame-paced sleep: a new sim frame is presented as soon as
         * the sim publishes it (a 16 ms key poll capped the UI at about half the sim rate). */
        int key = tg_ui_key(ui, 2);
        if (key == TG_UI_EXIT) break;
        int64_t now_ms = mono_ms();
#ifdef TG_HOST
        if (stop_at && now_ms >= stop_at) break;
        if (key == TG_UI_NONE) {
            /* the host toolkit returns from a TIMEOUT token at once: pace the loop */
            struct timespec tick = { 0, 15 * 1000000L };
            nanosleep(&tick, NULL);
        }
#endif
        if (key != TG_UI_NONE) {
            char b = 0;
            switch (key) {
                case TG_UI_UP: b = ST_KEY_UP; break;
                case TG_UI_DOWN: b = ST_KEY_DOWN; break;
                case TG_UI_LEFT: b = ST_KEY_LEFT; break;
                case TG_UI_RIGHT: b = ST_KEY_RIGHT; break;
                case TG_UI_OK: b = ST_KEY_OK; break;
                case TG_UI_BACK: b = ST_KEY_BACK; break;
                default: break;
            }
            if (b) key_send(&key_fd, run_dir, b, &key_retry_at, now_ms);
        }
        /* child gone? */
        if (!sim_dead) {
            int st = 0;
            if (waitpid(pid, &st, WNOHANG) == pid) {
                sim_dead = true;
                tgc_log('I', "sticktime", "sticktime_sim exited (status %d)", st);
                draw_message(ui, px, "StickTime", "The simulator stopped.");
                break;
            }
        }
        if (!fv.map) {
            if (now_ms >= frame_retry_at) {
                frame_retry_at = now_ms + 100;
                frame_open(&fv, run_dir);
            }
        }
        bool got = false;
        if (fv.map) {
            uint32_t flags = 0, seq = 0;
            if (frame_take(&fv, &flags, &seq)) {
                have_frame = true;
                last_flags = flags;
                last_redraw_ms = now_ms;
                stat_new++;
                got = true;
            } else if (have_frame && now_ms - last_redraw_ms >= 500) {
                last_redraw_ms = now_ms;
                got = true;           /* static screen: refresh the banner/overlay now and then */
            }
        }
        if (!got) continue;
#ifndef TG_HOST
        if (!(last_flags & (ST_FRAME_FLAG_FAILSAFE | ST_FRAME_FLAG_NO_RC))) {
            /* normal frame: RGB565 straight to the video plane (skips the BGRA canvas) */
            int64_t f0 = mono_us();
            tg_ui_present_rgb565(ui, frame_pixels(&fv), fv.w, fv.h);
            present_us += mono_us() - f0;
            stat_presented++;
            goto stats;
        }
#endif
        {
            int64_t t0 = mono_us();
            frame_blit_canvas(&fv, px);
            blit_us += mono_us() - t0;
        }
        if (last_flags & ST_FRAME_FLAG_FAILSAFE)
            overlay_banner(ui, "FAILSAFE", "RC link lost - throttle cut. Move the sticks to neutral to re-arm.", 0xFFB00020u);
        else if (last_flags & ST_FRAME_FLAG_NO_RC)
            overlay_banner(ui, "WAITING FOR RC STREAM", "Turn ELRS Joy on in Mods > ELRS Joy (close ELRS Sticks)", 0xFFB45309u);
#ifdef TG_HOST
        if (snap_every > 0 && have_presented && now_ms - last_present_ms < snap_every) continue;
        last_present_ms = now_ms;
        have_presented = true;
#endif
        {
            int64_t p0 = mono_us();
            tg_ui_present(ui);
            present_us += mono_us() - p0;
            stat_presented++;
        }
#ifndef TG_HOST
    stats:;
#endif
        if (now_ms - stat_at >= 2000) {
            double sec = (double)(now_ms - stat_at) / 1000.0;
            tgc_log('I', "sticktime", "ui: %d frames (%.1f fps), sim %.1f Hz; blit %.1f ms, present %.1f ms",
                    stat_presented, stat_presented / sec, stat_new / sec,
                    stat_presented ? blit_us / 1000.0 / stat_presented : 0.0,
                    stat_presented ? present_us / 1000.0 / stat_presented : 0.0);
            stat_at = now_ms;
            blit_us = present_us = 0;
            stat_presented = stat_new = 0;
        }
    }

    if (key_fd >= 0) close(key_fd);
    frame_close(&fv);
    tg_ui_close(ui);
    if (!sim_dead) {
        kill(pid, SIGTERM);
        for (int i = 0; i < 40; i++) {
            int st = 0;
            if (waitpid(pid, &st, WNOHANG) == pid) { pid = -1; break; }
            usleep(25000);
        }
        if (pid > 0) {
            kill(pid, SIGKILL);
            waitpid(pid, NULL, 0);
        }
    }
    tgc_log('I', "sticktime", "closed");
    return 0;
}
