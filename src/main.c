/* sticktime_sim: the StickTime Pi host ported to the Tinkergarten mod layout.
 *
 *   sticktime_sim [--base DIR] [--video tg|png|none] [--size WxH] [--frames N]
 *                 [--stream PATH] [--keys PATH] [--frame PATH] [--scenario FILE]
 *                 [--png-dir DIR] [--png-every N] [--print-template] [--version]
 *
 * The base directory holds the extracted game (sd/), fonts (fonts/), settings (sticktime.txt)
 * and state (state/). Run files (frame file, key socket) are written next to it in the mod's run
 * dir. Default base: $TG_RUN_ROOT/guerradr_sticktime or /data/tinkerglass/run/guerradr_sticktime.
 *
 * Video "tg" publishes RGB565 frames to the frame file that sticktime_ui presents with tg_ui;
 * "png" and "none" are for host tests. Input comes from ELRS Joy's stream.sock (input_tg.c) and
 * key bytes from sticktime_ui (keys_sock.c).
 *
 * GPL-2.0-only: this program and its sources contain no Tinkergarten SDK code (no `use` in
 * mod.json); the SDK-using UI bridge is the separate AGPL program sticktime_ui.
 */
#include "app.h"
#include "assets.h"
#include "frame_abi.h"
#include "host.h"
#include "input_tg.h"
#include "scenario.h"
#include "sim_shm.h"
#include "sys.h"
#include "video_tg.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  const char *base;
  char base_owned[512];
  const char *stream;
  const char *keys;
  const char *frame;
  const char *scenario;
  int frames;
  host_options_t h;
} args_t;

static void usage(FILE *f) {
  fputs("usage: sticktime_sim [--base DIR] [--video tg|png|none] [--size WxH] [--ipd METRES] [--frames N]\n"
        "                    [--input auto|elrs_wifi|dji_rc] [--stream PATH] [--keys PATH] [--frame PATH]\n"
        "                    [--scenario FILE] [--png-dir DIR] [--png-every N] [--print-template] [--version]\n", f);
}

static int parse(args_t *a, int argc, char **argv) {
  memset(a, 0, sizeof *a);
  a->h.rt_prio = 0;
  a->h.rt_cpu = -1;
  a->h.async_writes = true;
  for (int i = 1; i < argc; i++) {
    const char *o = argv[i];
    const char *v = i + 1 < argc ? argv[i + 1] : NULL;
#define TAKE(dst) do { if (!v) { fprintf(stderr, "%s needs a value\n", o); return -1; } dst = v; i++; } while (0)
    if (!strcmp(o, "--base")) TAKE(a->base);
    else if (!strcmp(o, "--stream")) TAKE(a->stream);
    else if (!strcmp(o, "--keys")) TAKE(a->keys);
    else if (!strcmp(o, "--frame")) TAKE(a->frame);
    else if (!strcmp(o, "--scenario")) TAKE(a->scenario);
    else if (!strcmp(o, "--video")) TAKE(a->h.video_backend);
    else if (!strcmp(o, "--png-dir")) TAKE(a->h.png_dir);
    else if (!strcmp(o, "--ipd")) {
      const char *s; TAKE(s);
      a->h.ipd = (float)atof(s);
      if (!(a->h.ipd >= 0.0f) || a->h.ipd > 1.0f) { fprintf(stderr, "bad --ipd %s\n", s); return -1; }
    }
    else if (!strcmp(o, "--input")) {
      TAKE(a->h.input_source);
      if (strcmp(a->h.input_source, "auto") && strcmp(a->h.input_source, "elrs_wifi") &&
          strcmp(a->h.input_source, "dji_rc")) {
        fprintf(stderr, "bad --input %s (auto, elrs_wifi, dji_rc)\n", a->h.input_source);
        return -1;
      }
    }
    else if (!strcmp(o, "--png-every")) { const char *s; TAKE(s); a->h.png_every = atoi(s); }
    else if (!strcmp(o, "--frames")) { const char *s; TAKE(s); a->frames = atoi(s); }
    else if (!strcmp(o, "--size")) {
      const char *s; TAKE(s);
      if (sscanf(s, "%dx%d", &a->h.render_w, &a->h.render_h) != 2 || a->h.render_w < 64 || a->h.render_h < 64 ||
          a->h.render_w > 4096 || a->h.render_h > 4096) {
        fprintf(stderr, "bad --size %s\n", s);
        return -1;
      }
    }
    else if (!strcmp(o, "--print-template")) { fputs(SETTINGS_TEMPLATE, stdout); exit(0); }
    else if (!strcmp(o, "--version")) { printf("sticktime_sim %s\n", STP_VERSION); exit(0); }
    else if (!strcmp(o, "--help") || !strcmp(o, "-h")) { usage(stdout); exit(0); }
    else { fprintf(stderr, "unknown option %s\n", o); usage(stderr); return -1; }
#undef TAKE
  }
  if (!a->base) {
    const char *root = getenv("TG_RUN_ROOT");
    if (!root || !*root) root = ".";
    snprintf(a->base_owned, sizeof a->base_owned, "%s/" ST_RUN_ID, root);
    a->base = a->base_owned;
  }
  if (!a->h.render_w) { a->h.render_w = 854; a->h.render_h = 480; }
  return 0;
}

static void set_paths(app_t *app, const char *base) {
  app_paths_t *p = &app->paths;
  plat_strlcpy(p->base, base, sizeof p->base);
  snprintf(p->settings, sizeof p->settings, "%s/sticktime.txt", base);
  snprintf(p->sd, sizeof p->sd, "%s/sd", base);
  snprintf(p->fonts, sizeof p->fonts, "%s/fonts", base);
  snprintf(p->state, sizeof p->state, "%s/state", base);
  p->libexec[0] = 0;
  p->web[0] = 0;
  plat_strlcpy(p->script, "/SCRIPTS/TOOLS/StickTime.lua", sizeof p->script);
}

typedef struct {
  float work_ms[128];
  int n;
  int64_t budget_us;
} pacer_t;

static int cmpf(const void *a, const void *b) {
  float x = *(const float *)a, y = *(const float *)b;
  return x < y ? -1 : x > y;
}

static void pacer_note(pacer_t *p, int64_t work_us, int64_t period_us, bool missed) {
  p->work_ms[p->n++ % 128] = (float)(work_us / 1000.0);
  int n = p->n < 128 ? p->n : 128;
  float tmp[128];
  memcpy(tmp, p->work_ms, sizeof(float) * (size_t)n);
  qsort(tmp, (size_t)n, sizeof(float), cmpf);
  int64_t p95 = (int64_t)(tmp[(n * 95) / 100 < n ? (n * 95) / 100 : n - 1] * 1000.0f);
  int64_t b = p95 + 500;
  if (missed) b = p->budget_us + 2000 > b ? p->budget_us + 2000 : b;
  if (b < p->budget_us) b = p->budget_us - (p->budget_us - b) / 16;
  if (b < 1000) b = 1000;
  if (b > period_us - 1000) b = period_us - 1000;
  p->budget_us = b;
}

/* What the frame header tells sticktime_ui about the RC link and the game. */
static uint32_t frame_status(host_t *h, int64_t now_us) {
  uint32_t flags = 0;
  if (h->tg) {
    tg_input_status_t ts;
    rc_input_status(h->tg, now_us, &ts);
    if (ts.link_ok) flags |= ST_FRAME_FLAG_LINK_OK;
    else if (ts.failsafe) flags |= ST_FRAME_FLAG_FAILSAFE;
    else flags |= ST_FRAME_FLAG_NO_RC;
  }
  if (!(h->etx && etx_loaded(h->etx) && h->last_result == 0)) flags |= ST_FRAME_FLAG_GAME_ERR;
  if (h->opt.ipd > 0) flags |= ST_FRAME_FLAG_STEREO_SBS;
  return flags;
}

/* Frame loop adapted from sticktime-pi's main.c (device_loop): late-latching pacer, software
 * clock pacing for the tg/none backends. */
static int sim_loop(host_t *h, int max_frames) {
  volatile int *quit = sys_quit_flag();
  pacer_t pc;
  memset(&pc, 0, sizeof pc);
  int64_t period = video_period_us(h->video);
  if (period <= 0) period = 16667;
  pc.budget_us = period / 3;
  int64_t sample = plat_now_us();
  int64_t last_deadline = 0;
  int frames = 0;
  while (!*quit && !h->quit && (!max_frames || frames < max_frames)) {
    bool missed = false;
    if (video_pending(h->video)) {
      int64_t vb = 0;
      if (video_wait(h->video, 100, &vb) == 0) {
        video_stats_t vs;
        video_get_stats(h->video, &vs);
        missed = vs.missed != h->video_missed_seen;
        h->video_missed_seen = vs.missed;
        host_note_shown(h, vb, sample, period);
      }
    }
    period = video_period_us(h->video);
    if (period <= 0) period = 16667;
    int64_t now = plat_now_us();
    int64_t deadline = video_deadline_us(h->video, now);
    int64_t start = deadline - pc.budget_us;
    if (start > now && start - now < 2 * period) plat_sleep_until_us(start);
    h->frame_dt_us = video_frame_dt(deadline, last_deadline, period);
    last_deadline = deadline;
    sample = plat_now_us();
    /* keys and stream are polled inside host_frame (poll_inputs) */
    host_frame(h, sample);
    video_tg_set_status(h->video, frame_status(h, sample));
    host_present(h);
    int64_t done = plat_now_us();
    pacer_note(&pc, done - sample, period, missed);
    h->pacer_budget_us = pc.budget_us;
    host_publish(h, done);
    if (h->etx) etx_gc_step(h->etx, 2);
    frames++;
  }
  return 0;
}

int main(int argc, char **argv) {
  args_t a;
  if (parse(&a, argc, argv) != 0) return 2;
  static app_t app;
  app_init(&app);
  set_paths(&app, a.base);
  plat_net_init();
  if (assets_ensure(app.paths.base) != 0) app_log(&app, "assets: can't extract the game files into %s", app.paths.base);
  plat_mkdirs(app.paths.state);

  if (a.scenario) return scenario_run(&app, &a.h, a.scenario);
  if (!a.h.video_backend) a.h.video_backend = "tg";

  char run_frame[1024], run_keys[1024];
  if (!a.frame) {
    snprintf(run_frame, sizeof run_frame, "%s/" ST_FRAME_NAME, a.base);
    a.h.frame_path = run_frame;
  } else a.h.frame_path = a.frame;
  if (!a.keys) {
    snprintf(run_keys, sizeof run_keys, "%s/" ST_KEYS_NAME, a.base);
    a.h.keys_path = run_keys;
  } else a.h.keys_path = a.keys;
  a.h.stream_path = a.stream;

  static host_t h;
  if (host_init(&h, &app, &a.h) != 0) {
    app_log(&app, "fatal: %s", h.err);
    return 1;
  }
  app_log(&app, "sticktime_sim %s: %s", app.version, h.vinfo.desc);
  sim_loop(&h, a.frames);
  app_log(&app, "stopping");
  host_close(&h);
  return 0;
}
