/* sticktime_ui: the Tinkerglass front end of StickTime.
 *
 * Opens a full-screen tg_ui app (tg_ui_open/tg_ui_close take and release the display lease),
 * starts the GPL sticktime_sim child program next to this binary, shows the RGB565 frames it
 * publishes in the run dir's frame file (frame_abi.h), forwards the goggle buttons over the key
 * socket, and overlays the RC link state (FAILSAFE / waiting for RC).
 *
 * This program is AGPL-3.0-or-later (it uses the Tinkerglass UI toolkit). It never links or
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
#include <sys/syscall.h>
#endif

#include "frame_abi.h"
#include "mcu_temp.h"
#include "tg_config.h"
#include "tg_ui.h"
#include "tgc.h"

/* vendored toolkit extensions (vendor/tgkit/ui.c, see PROVENANCE.md): present a small RGB565
 * frame straight into the video plane without the 1920x1080 BGRA canvas, and the stereo 3D
 * two-plane path (VOP0 left eye + VOP1 right eye at timing 1901) */
int tg_ui_present_rgb565(tg_ui *ui, const uint16_t *src, int w, int h);
int tg_ui_stereo_enable(tg_ui *ui);
void tg_ui_stereo_disable(tg_ui *ui);
int tg_ui_present_rgb565_stereo(tg_ui *ui, const uint16_t *src, int w, int h);
int tg_ui_present_stereo_canvas(tg_ui *ui);
void tg_ui_reset_stale_3d(void);
void tg_ui_install_timing_guard(void);    /* restores 2D timing if this UI process dies */
void tg_ui_set_fps(tg_ui *ui, int show, int fps);   /* real presented fps overlay on the frames */

/* The game's Show FPS setting lives in its save file (sd/SCRIPTS/TOOLS/StickTime.dat, "fps=1").
 * The game no longer draws its own counter; when this is on, the UI draws the real presented
 * frames/s at the bottom centre instead. */
static int game_show_fps(const char *run_dir) {
    char path[1200], buf[2048];
    snprintf(path, sizeof path, "%s/sd/SCRIPTS/TOOLS/StickTime.dat", run_dir);
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    size_t n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    buf[n] = 0;
    for (char *p = strstr(buf, "fps="); p; p = strstr(p + 1, "fps="))
        if (p == buf || p[-1] == ' ' || p[-1] == '\n' || p[-1] == '\t') return atoi(p + 4) != 0;
    return 0;
}

#define OUT_W TG_UI_W
#define OUT_H TG_UI_H

/* Battery pack MCU temperature: best-effort read of the newest DUSS7F line in the goggles'
 * blackbox system log (same source as flightdeck), polled every 5 s; appended to the 2 s
 * stats log as "; tmp NN.N C" (or "tmp n/a"). No screen overlay. */
#ifndef TG_HOST
#define MCU_TEMP_PATH "/blackbox/system/system.log"
#define MCU_TEMP_POLL_MS 5000
static int mcu_temp_c10 = ST_MCU_TEMP_UNSET;
static int64_t mcu_temp_at = -100000;
static void mcu_temp_update(int64_t now_ms) {
    if (now_ms - mcu_temp_at < MCU_TEMP_POLL_MS) return;
    mcu_temp_at = now_ms;
    int c10 = 0;
    mcu_temp_c10 = st_mcu_temp_read(MCU_TEMP_PATH, &c10) ? c10 : ST_MCU_TEMP_UNSET;
}
#endif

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

#ifdef TG_HOST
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
#else
/* RAM-backed shared frame buffer: an anonymous memfd (fallback: an unlinked file on the /dev/shm
 * or /tmp tmpfs), mapped here and passed to sticktime_sim by fd. No per-frame flash writes. */
static bool frame_open_shm(frame_view_t *f, uint32_t w, uint32_t h) {
    size_t len = (size_t)ST_FRAME_HDR_BYTES + (size_t)w * (size_t)h * 2u;
    int fd = -1;
    int is_memfd = 0;
#ifdef SYS_memfd_create
    fd = (int)syscall(SYS_memfd_create, "sticktime-frame", 1u /* MFD_CLOEXEC */);
    if (fd >= 0) { is_memfd = 1; if (ftruncate(fd, (off_t)len) != 0) { close(fd); fd = -1; is_memfd = 0; } }
#endif
    if (fd < 0) {
        const char *dir = access("/dev/shm", W_OK) == 0 ? "/dev/shm" : "/tmp";
        char path[160];
        snprintf(path, sizeof path, "%s/sticktime-frame-%d", dir, (int)getpid());
        fd = open(path, O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
        if (fd >= 0) {
            unlink(path);
            if (ftruncate(fd, (off_t)len) != 0) {
                close(fd);
                fd = -1;
            }
        }
    }
    if (fd < 0) {
        tgc_log('E', "sticktime", "frame shared memory: %s", strerror(errno));
        return false;
    }
    void *m = mmap(NULL, len, PROT_READ, MAP_SHARED, fd, 0);
    if (m == MAP_FAILED) {
        tgc_log('E', "sticktime", "frame shared memory mmap: %s", strerror(errno));
        close(fd);
        return false;
    }
    tgc_log('I', "sticktime", "frame buffer: %s (RAM), %u kB, %ux%u", is_memfd ? "memfd" : "tmpfs file",
            (unsigned)(len / 1024), w, h);
    memset(f, 0, sizeof *f);
    f->fd = fd;
    f->map = m;
    f->len = len;
    f->last_seq = 0;
    return true;
}
#endif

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

/* RGB565 -> the 1920x1080 BGRA canvas (overlay banner states and host dumps).
 * A stereo SBS frame has both eyes side by side; the canvas is one eye (the stereo overlay
 * path sends the canvas to both VOPs), so blit only the left eye. Blitting the whole SBS
 * width squeezed both eyes into one picture on the screen. */
static void frame_blit_canvas(const frame_view_t *f, uint32_t *px) {
    const uint16_t *src = frame_pixels(f);
    const st_frame_hdr *hd = (const st_frame_hdr *)f->map;
    const int stride = f->w;                    /* source row stride (full frame width) */
    int sw = f->w;                              /* source width of the blitted view */
    if ((hd->flags & ST_FRAME_FLAG_STEREO_SBS) && sw >= 2) sw /= 2;
    int sx = (sw > 0 && OUT_W % sw == 0) ? OUT_W / sw : 0;
    int sy = (f->h > 0 && OUT_H % f->h == 0) ? OUT_H / f->h : 0;
    if (sx > 0 && sy > 0) {
        /* exact integer upscale (e.g. 640x360 -> 1920x1080 at 3x3): one LUT lookup per source
         * pixel, the horizontal copies written together and the extra rows memcpy'd */
        for (int y = 0; y < f->h; y++) {
            const uint16_t *srow = src + (size_t)y * stride;
            uint32_t *d0 = px + (size_t)(y * sy) * OUT_W;
            if (sx == 1) {
                for (int x = 0; x < OUT_W; x++) d0[x] = g_lut[srow[x]];
            } else if (sx == 2) {
                for (int x = 0; x < sw; x++) {
                    uint32_t v = g_lut[srow[x]];
                    uint64_t pair = (uint64_t)v | ((uint64_t)v << 32);
                    memcpy(d0 + 2 * x, &pair, 8);
                }
            } else if (sx == 3) {
                for (int x = 0; x < sw; x++) {
                    uint32_t v = g_lut[srow[x]];
                    d0[3 * x] = v;
                    d0[3 * x + 1] = v;
                    d0[3 * x + 2] = v;
                }
            } else {
                for (int x = 0; x < sw; x++) {
                    uint32_t v = g_lut[srow[x]];
                    uint32_t *d = d0 + x * sx;
                    for (int k = 0; k < sx; k++) d[k] = v;
                }
            }
            for (int r = 1; r < sy; r++)
                memcpy(px + (size_t)(y * sy + r) * OUT_W, d0, (size_t)OUT_W * 4);
        }
    } else {
        uint16_t *xl = f->xlut;
        static uint16_t eye_xlut[OUT_W];
        if (sw != f->w) {
            for (int i = 0; i < OUT_W; i++) eye_xlut[i] = (uint16_t)((uint64_t)i * sw / OUT_W);
            xl = eye_xlut;
        }
        for (int y = 0; y < OUT_H; y++) {
            const uint16_t *srow = src + (size_t)f->ylut[y] * stride;
            uint32_t *drow = px + (size_t)y * OUT_W;
            for (int x = 0; x < OUT_W; x++) drow[x] = g_lut[srow[xl[x]]];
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

static void draw_message(tg_ui *ui, uint32_t *px, const char *title, const char *text, bool stereo) {
    (void)px;
    tg_ui_gradient(ui, 0xFF071216u, 0xFF0D1B20u);
    int tw = tg_ui_text_width(ui, TG_FONT_TITLE, title);
    tg_ui_text(ui, TG_FONT_TITLE, (OUT_W - tw) / 2, OUT_H / 2 - 70, title, 0xFFE8F1F1u);
    int mw = tg_ui_text_width(ui, TG_FONT_BODY, text);
    tg_ui_text(ui, TG_FONT_BODY, (OUT_W - mw) / 2, OUT_H / 2 + 10, text, 0xFF93A7ABu);
    if (!(stereo && tg_ui_present_stereo_canvas(ui) == 0)) tg_ui_present(ui);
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

/* ---- simulator child ------------------------------------------------------------------ */

/* The size and eye baseline the sim renders at for a config: mono frames are per-eye size
 * (render_res); stereo frames are side by side (2 * eye width x eye height) and the sim sets
 * STICKTIME_STEREO / STICKTIME_IPD for the game's stereo patch. allow_stereo false (the
 * display's 3D setup failed) forces the mono frame for the same config. */
static void sim_args(const st_config_t *cfg, bool allow_stereo, char *size, size_t n, float *ipd,
                     int *fw, int *fh) {
    int ew, eh;
    st_config_eye_size(cfg, &ew, &eh);
    if (allow_stereo && !strcmp(cfg->stereo, "sbs")) {
        snprintf(size, n, "%dx%d", 2 * ew, eh);
        *ipd = st_config_ipd_m(cfg);
        if (fw) *fw = 2 * ew;
        if (fh) *fh = eh;
    } else {
        snprintf(size, n, "%dx%d", ew, eh);
        *ipd = 0;
        if (fw) *fw = ew;
        if (fh) *fh = eh;
    }
}

static pid_t sim_spawn(const char *sim, const char *run_dir, const char *size, float ipd, const char *input,
                       int frame_fd) {
    char ipd_s[32];
    snprintf(ipd_s, sizeof ipd_s, "%.3f", (double)ipd);
    pid_t pid = fork();
    if (pid == 0) {
        unsetenv("LD_PRELOAD");
#ifdef __linux__
        prctl(PR_SET_PDEATHSIG, SIGTERM);
#endif
#ifndef TG_HOST
        /* pass the RAM-backed frame buffer as a fixed inherited fd (see frame_abi.h) */
        if (frame_fd >= 0) {
            if (dup2(frame_fd, ST_FRAME_FD_NUM) < 0) _exit(126);
            char fdbuf[16];
            snprintf(fdbuf, sizeof fdbuf, "%d", ST_FRAME_FD_NUM);
            setenv(ST_FRAME_FD_ENV, fdbuf, 1);
        } else {
            unsetenv(ST_FRAME_FD_ENV);
        }
#else
        (void)frame_fd;
#endif
        if (ipd > 0)
            execl(sim, "sticktime_sim", "--base", run_dir, "--video", "tg", "--size", size, "--ipd", ipd_s,
                  "--input", input, (char *)NULL);
        else
            execl(sim, "sticktime_sim", "--base", run_dir, "--video", "tg", "--size", size, "--input", input,
                  (char *)NULL);
        _exit(127);
    }
    return pid;
}

static void sim_stop(pid_t *pid) {
    if (*pid <= 0) return;
    kill(*pid, SIGTERM);
    for (int i = 0; i < 40; i++) {
        int st = 0;
        if (waitpid(*pid, &st, WNOHANG) == *pid) { *pid = -1; return; }
        usleep(25000);
    }
    kill(*pid, SIGKILL);
    waitpid(*pid, NULL, 0);
    *pid = -1;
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
    tg_ui_reset_stale_3d();      /* after a SIGKILLed stereo session: VOP0 back to 2D timing */

    frame_view_t fv;
    memset(&fv, 0, sizeof fv);
    fv.fd = -1;

    /* $TG_CONFIG_FILE: stereo / eye_sep / render_res / input_source (re-read every 500 ms; a
     * change restarts the sim with the new arguments) */
    st_config_t cfg, cfg_new;
    st_config_load(&cfg, NULL);
    /* The display-timing guard is only needed when 3D stereo is requested; mono starts no
     * helper process. The initial call happens before tg_ui_open; a live switch to sbs
     * installs it once, before the sim restarts and stereo timing is enabled. */
    if (!strcmp(cfg.stereo, "sbs")) tg_ui_install_timing_guard();
    char cur_size[32];
    float cur_ipd = 0;
    int cur_w = 0, cur_h = 0;
    bool stereo_failed = false;  /* stereo setup failed: this config stays mono until it changes */
    sim_args(&cfg, true, cur_size, sizeof cur_size, &cur_ipd, &cur_w, &cur_h);
    tgc_log('I', "sticktime", "config: stereo=%s eye_sep=%d render_res=%s input=%s -> sim --size %s%s",
            cfg.stereo, cfg.eye_sep, cfg.render_res, cfg.input_source, cur_size, cur_ipd > 0 ? " --ipd" : "");

    int frame_fd = -1;
#ifndef TG_HOST
    if (!frame_open_shm(&fv, (uint32_t)cur_w, (uint32_t)cur_h)) return 1;
    frame_fd = fv.fd;
#endif
    pid_t pid = sim_spawn(sim, run_dir, cur_size, cur_ipd, cfg.input_source, frame_fd);
    if (pid < 0) {
        tgc_log('E', "sticktime", "fork failed: %s", strerror(errno));
        return 1;
    }
    tgc_log('I', "sticktime", "started sticktime_sim pid %d (%s, base %s, size %s%s, ipd %.3f, input %s)", (int)pid, sim,
            run_dir, cur_size, cur_ipd > 0 ? " sbs" : " mono", (double)cur_ipd, cfg.input_source);

    tg_ui *ui = tg_ui_open("sticktime");
    if (!ui) {
        kill(pid, SIGTERM);
        waitpid(pid, NULL, 0);
        return 1;
    }
    tg_ui_key_sounds(ui);
    uint32_t *px = tg_ui_pixels(ui);

    int key_fd = -1;
    int64_t key_retry_at = 0;
    int64_t frame_retry_at = 0;
    bool have_frame = false;
    bool sim_dead = false;
    int64_t last_redraw_ms = 0;
    uint32_t last_flags = 0;
    bool stereo_active = false;  /* the two-plane 3D display is on for the current sim */
    /* real presented fps overlay (the game's Show FPS setting, drawn by the presenter) */
    int show_fps = game_show_fps(run_dir);
    int fps_frames = 0, fps_val = 0, fps_valid = 0;
    int64_t fps_at = mono_ms();
#ifdef TG_HOST
    /* host tests: limit the PPM dumps and the run time */
    const char *snap_s = getenv("STICKTIME_UI_SNAPSHOT_MS");
    const char *run_s = getenv("STICKTIME_UI_RUN_MS");
    int64_t snap_every = snap_s ? atoll(snap_s) : 0;
    int64_t stop_at = run_s ? mono_ms() + atoll(run_s) : 0;
    int64_t last_present_ms = 0;
    bool have_presented = false;
#endif

    draw_message(ui, px, "StickTime", "Starting...", false);

    int64_t stat_at = mono_ms();
    int64_t blit_us = 0, present_us = 0;
    int stat_presented = 0, stat_new = 0;
    int64_t cfg_at = 0;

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
        if (now_ms >= cfg_at) {
            cfg_at = now_ms + 500;
            show_fps = game_show_fps(run_dir);
            st_config_load(&cfg_new, NULL);
            if (st_config_diff(&cfg_new, &cfg)) {
                bool respawn = strcmp(cfg_new.render_res, cfg.render_res) || strcmp(cfg_new.stereo, cfg.stereo) ||
                               cfg_new.eye_sep != cfg.eye_sep || strcmp(cfg_new.input_source, cfg.input_source);
                tgc_log('I', "sticktime", "config: stereo=%s eye_sep=%d render_res=%s input=%s%s", cfg_new.stereo,
                        cfg_new.eye_sep, cfg_new.render_res, cfg_new.input_source,
                        respawn ? " -> restarting sim" : "");
                if (!strcmp(cfg_new.stereo, "sbs")) tg_ui_install_timing_guard();
                cfg = cfg_new;
                stereo_failed = false;
                if (respawn) goto respawn;
            }
        }
        /* child gone? */
        if (!sim_dead) {
            int st = 0;
            if (waitpid(pid, &st, WNOHANG) == pid) {
                sim_dead = true;
                tgc_log('I', "sticktime", "sticktime_sim exited (status %d)", st);
                draw_message(ui, px, "StickTime", "The simulator stopped.", stereo_active);
                break;
            }
        }
#ifdef TG_HOST
        if (!fv.map) {
            if (now_ms >= frame_retry_at) {
                frame_retry_at = now_ms + 100;
                frame_open(&fv, run_dir);
            }
        }
#endif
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
        /* stereo: the first side-by-side frame turns the two-plane 3D display on */
        if (!stereo_active && !stereo_failed && !strcmp(cfg.stereo, "sbs") &&
            (last_flags & ST_FRAME_FLAG_STEREO_SBS) && fv.w > 0) {
            if (tg_ui_stereo_enable(ui) == 0) {
                stereo_active = true;
                tgc_log('I', "sticktime", "stereo: two-plane 3D on (VOP0 + VOP1, %dx%d per eye)", fv.w / 2, fv.h);
            } else {
                stereo_failed = true;
                tgc_log('W', "sticktime", "stereo: display setup failed, falling back to mono");
                goto respawn;
            }
        }
#ifdef TG_HOST
        if (snap_every > 0 && have_presented && now_ms - last_present_ms < snap_every) continue;
        last_present_ms = now_ms;
        have_presented = true;
#endif
        if (!(last_flags & (ST_FRAME_FLAG_FAILSAFE | ST_FRAME_FLAG_NO_RC))) {
            /* normal frame: RGB565 straight to the video plane(s) (skips the BGRA canvas) */
            int64_t f0 = mono_us();
            int64_t fnow = mono_ms();
            fps_frames++;
            if (fnow - fps_at >= 500) {
                fps_val = (int)((fps_frames * 1000 + (fnow - fps_at) / 2) / (fnow - fps_at));
                fps_valid = 1;
                fps_frames = 0;
                fps_at = fnow;
            }
            tg_ui_set_fps(ui, show_fps && fps_valid, fps_val);
            int rc;
            if (stereo_active) rc = tg_ui_present_rgb565_stereo(ui, frame_pixels(&fv), fv.w, fv.h);
            else rc = tg_ui_present_rgb565(ui, frame_pixels(&fv), fv.w, fv.h);
            if (rc == 0) {
                present_us += mono_us() - f0;
                stat_presented++;
                goto stats;
            }
        }
        fps_frames = 0;
        fps_at = mono_ms();
        fps_valid = 0;
        tg_ui_set_fps(ui, 0, 0);
        {
            int64_t t0 = mono_us();
            frame_blit_canvas(&fv, px);
            blit_us += mono_us() - t0;
        }
        if (last_flags & ST_FRAME_FLAG_FAILSAFE)
            overlay_banner(ui, "FAILSAFE", "RC link lost - throttle cut. Move the sticks to neutral to re-arm.", 0xFFB00020u);
        else if (last_flags & ST_FRAME_FLAG_NO_RC)
            overlay_banner(ui, "WAITING FOR RC STREAM", "Turn ELRS Joy on in Mods > ELRS Joy (close ELRS Sticks)", 0xFFB45309u);
        {
            int64_t p0 = mono_us();
            int shown = 0;
            if (stereo_active)
                shown = tg_ui_present_stereo_canvas(ui) == 0;   /* same banner in both eyes */
            else {
                tg_ui_present(ui);
                shown = 1;
            }
            if (shown) {
                present_us += mono_us() - p0;
                stat_presented++;
            }
        }
    stats:;
        if (now_ms - stat_at >= 2000) {
            double sec = (double)(now_ms - stat_at) / 1000.0;
#ifndef TG_HOST
            mcu_temp_update(now_ms);
#endif
            char tmp_s[24];
#ifdef TG_HOST
            snprintf(tmp_s, sizeof tmp_s, "n/a");
#else
            if (mcu_temp_c10 != ST_MCU_TEMP_UNSET) {
                int v = mcu_temp_c10, av = v < 0 ? -v : v;
                snprintf(tmp_s, sizeof tmp_s, "%s%d.%d C", v < 0 ? "-" : "", av / 10, av % 10);
            } else {
                snprintf(tmp_s, sizeof tmp_s, "n/a");
            }
#endif
            tgc_log('I', "sticktime", "ui: %d frames (%.1f fps), sim %.1f Hz; blit %.1f ms, present %.1f ms; tmp %s",
                    stat_presented, stat_presented / sec, stat_new / sec,
                    stat_presented ? blit_us / 1000.0 / stat_presented : 0.0,
                    stat_presented ? present_us / 1000.0 / stat_presented : 0.0, tmp_s);
            stat_at = now_ms;
            blit_us = present_us = 0;
            stat_presented = stat_new = 0;
        }
        continue;

    respawn:;
        if (stereo_active) {
            tg_ui_stereo_disable(ui);
            stereo_active = false;
        }
        sim_stop(&pid);
        frame_close(&fv);
#ifdef TG_HOST
        {
            char fp[1200];
            snprintf(fp, sizeof fp, "%s/" ST_FRAME_NAME, run_dir);
            unlink(fp);
        }
#endif
        if (key_fd >= 0) { close(key_fd); key_fd = -1; }
        sim_args(&cfg, !stereo_failed, cur_size, sizeof cur_size, &cur_ipd, &cur_w, &cur_h);
#ifndef TG_HOST
        if (!frame_open_shm(&fv, (uint32_t)cur_w, (uint32_t)cur_h)) {
            draw_message(ui, px, "StickTime", "The simulator stopped.", false);
            break;
        }
        frame_fd = fv.fd;
#endif
        pid = sim_spawn(sim, run_dir, cur_size, cur_ipd, cfg.input_source, frame_fd);
        if (pid < 0) {
            tgc_log('E', "sticktime", "fork failed: %s", strerror(errno));
            draw_message(ui, px, "StickTime", "The simulator stopped.", false);
            break;
        }
        tgc_log('I', "sticktime", "started sticktime_sim pid %d (size %s%s, ipd %.3f, input %s)", (int)pid, cur_size,
                cur_ipd > 0 ? " sbs" : " mono", (double)cur_ipd, cfg.input_source);
        sim_dead = false;
        have_frame = false;
        last_flags = 0;
        frame_retry_at = 0;
        fps_frames = 0;
        fps_at = mono_ms();
        fps_valid = 0;
        tg_ui_set_fps(ui, 0, 0);
        draw_message(ui, px, "StickTime", "Starting...", false);
    }

    if (key_fd >= 0) close(key_fd);
    frame_close(&fv);
    tg_ui_close(ui);
    sim_stop(&pid);
    tgc_log('I', "sticktime", "closed");
    return 0;
}
