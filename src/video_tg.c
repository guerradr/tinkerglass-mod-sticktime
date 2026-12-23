/* Video backend "tg": frame buffer for sticktime_ui. See video_tg.h. GPL-2.0-only.
 * If $STICKTIME_FRAME_FD is set (sticktime_ui on device), the frame lives in that pre-sized
 * shared-memory fd (a memfd in RAM; no flash writes). Otherwise the frame file path comes from
 * video_config_t.device (host_options_t.frame_path), else
 * $TG_RUN_ROOT/guerradr_sticktime/frame, else /data/tinkerglass/run/guerradr_sticktime/frame
 * (host tests and direct simulator runs).
 * Pacing is the same 60 Hz software clock as the "none" backend. */
#include "video_tg.h"
#include "frame_abi.h"
#include "plat.h"
#include "sim_shm.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  video_t base;
  sim_shm_t *shm;
  int w, h;
  uint32_t flags;
  char path[512];
} tgv_t;

static int tg_present(video_t *v, const uint16_t *fb) {
  tgv_t *t = (tgv_t *)v;
  if (v->soft_due_us) video_soft_wait(v, 1000, NULL);   /* the previous frame first */
  int64_t now = plat_now_us();
  video_soft_queue(v, now);
  sim_shm_present(t->shm, fb, t->flags, now);
  return 0;
}
static int  tg_wait(video_t *v, int timeout_ms, int64_t *t_us) { return video_soft_wait(v, timeout_ms, t_us); }
static bool tg_pending(const video_t *v) { return video_soft_pending(v); }
static int  tg_fd(const video_t *v) { (void)v; return -1; }
static void tg_close(video_t *v) {
  tgv_t *t = (tgv_t *)v;
  sim_shm_close(t->shm);
  free(t);
}
static const video_ops_t tg_ops = { tg_present, tg_wait, tg_pending, tg_fd, tg_close, NULL, NULL, NULL, NULL };

video_t *video_tg_open(const video_config_t *c, video_info_t *info, char *err, int errlen) {
  tgv_t *t = calloc(1, sizeof *t);
  if (!t) {
    if (err && errlen > 0) snprintf(err, (size_t)errlen, "out of memory");
    return NULL;
  }
  int w = c && c->render_w > 0 ? c->render_w : 854;
  int h = c && c->render_h > 0 ? c->render_h : 480;
  if (w < 64 || h < 64 || w > 4096 || h > 4096) {
    if (err && errlen > 0) snprintf(err, (size_t)errlen, "tg: bad render size %dx%d", w, h);
    free(t);
    return NULL;
  }
  char e[160] = "";
  int shm_fd = -1;
  const char *fdenv = getenv(ST_FRAME_FD_ENV);
  if (fdenv && *fdenv) {
    char *end = NULL;
    long fdv = strtol(fdenv, &end, 10);
    if (!end || *end || fdv < 0 || fdv > 65535) {
      if (err && errlen > 0) snprintf(err, (size_t)errlen, "tg: bad %s=%s", ST_FRAME_FD_ENV, fdenv);
      free(t);
      return NULL;
    }
    shm_fd = (int)fdv;
    t->shm = sim_shm_create_fd((int)fdv, w, h, e, sizeof e);
  } else {
    if (c && c->device && *c->device) {
      snprintf(t->path, sizeof t->path, "%s", c->device);
    } else {
      const char *root = getenv("TG_RUN_ROOT");
      if (!root || !*root) root = ".";
      snprintf(t->path, sizeof t->path, "%s/" ST_RUN_ID "/" ST_FRAME_NAME, root);
    }
    t->shm = sim_shm_create(t->path, w, h, e, sizeof e);
  }
  if (!t->shm) {
    if (err && errlen > 0) snprintf(err, (size_t)errlen, "tg: %s", e);
    free(t);
    return NULL;
  }
  t->w = w;
  t->h = h;
  video_base_init(&t->base, &tg_ops, c, 60.0);
  video_info_t *i = &t->base.info;
  plat_strlcpy(i->backend, "tg", sizeof i->backend);
  i->render_w = i->mode_w = i->view_w = w;
  i->render_h = i->mode_h = i->view_h = h;
  i->hz = 60.0;
  if (shm_fd >= 0)
    snprintf(i->desc, sizeof i->desc, "shared-memory frame buffer (RAM fd %d), %dx%d at 60 Hz", shm_fd, w, h);
  else
    snprintf(i->desc, sizeof i->desc, "frame file %.70s, %dx%d at 60 Hz", t->path, w, h);
  if (info) *info = t->base.info;
  return &t->base;
}

void video_tg_set_status(video_t *v, uint32_t flags) {
  if (v && v->ops == &tg_ops) ((tgv_t *)v)->flags = flags;
}
