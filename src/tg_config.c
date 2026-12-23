/* StickTime mod configuration: see tg_config.h. AGPL-3.0-or-later. */
#include "tg_config.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void copy_str(char *dst, size_t n, const char *src) {
  if (!n) return;
  strncpy(dst, src, n - 1);
  dst[n - 1] = 0;
}

void st_config_defaults(st_config_t *c) {
  memset(c, 0, sizeof *c);
  copy_str(c->stereo, sizeof c->stereo, "off");
  c->eye_sep = 4;
  copy_str(c->render_res, sizeof c->render_res, "auto");
  copy_str(c->input_source, sizeof c->input_source, "auto");
}

static char *trim(char *s) {
  while (*s && isspace((unsigned char)*s)) s++;
  size_t n = strlen(s);
  while (n > 0 && isspace((unsigned char)s[n - 1])) s[--n] = 0;
  return s;
}

void st_config_parse(st_config_t *c, const char *text) {
  if (!c || !text) return;
  const char *p = text;
  while (*p) {
    const char *nl = strchr(p, '\n');
    size_t len = nl ? (size_t)(nl - p) : strlen(p);
    char line[256];
    if (len >= sizeof line) len = sizeof line - 1;
    memcpy(line, p, len);
    line[len] = 0;
    p = nl ? nl + 1 : p + strlen(p);
    char *eq = strchr(line, '=');
    if (!eq) continue;
    *eq = 0;
    char *k = trim(line), *v = trim(eq + 1);
    if (!*k) continue;
    if (!strcmp(k, "stereo")) {
      if (!strcmp(v, "sbs")) copy_str(c->stereo, sizeof c->stereo, "sbs");
      else if (!strcmp(v, "off")) copy_str(c->stereo, sizeof c->stereo, "off");
    } else if (!strcmp(k, "eye_sep")) {
      int n = atoi(v);
      if (n >= 1 && n <= 10) c->eye_sep = n;
    } else if (!strcmp(k, "render_res")) {
      if (!strcmp(v, "auto") || !strcmp(v, "640x360") || !strcmp(v, "960x540") ||
          !strcmp(v, "1280x720") || !strcmp(v, "1920x1080"))
        copy_str(c->render_res, sizeof c->render_res, v);
    } else if (!strcmp(k, "input_source")) {
      if (!strcmp(v, "auto") || !strcmp(v, "elrs_wifi") || !strcmp(v, "dji_rc"))
        copy_str(c->input_source, sizeof c->input_source, v);
    }
  }
}

int st_config_load(st_config_t *c, const char *path) {
  st_config_defaults(c);
  if (!path || !*path) path = getenv("TG_CONFIG_FILE");
  if (!path || !*path) return 0;
  FILE *f = fopen(path, "r");
  if (!f) return 0;
  char buf[4096];
  size_t n = fread(buf, 1, sizeof buf - 1, f);
  fclose(f);
  buf[n] = 0;
  st_config_parse(c, buf);
  return 1;
}

bool st_config_diff(const st_config_t *a, const st_config_t *b) {
  return strcmp(a->stereo, b->stereo) || a->eye_sep != b->eye_sep || strcmp(a->render_res, b->render_res) ||
         strcmp(a->input_source, b->input_source);
}

void st_config_eye_size(const st_config_t *c, int *w, int *h) {
  /* auto (the default): 960x540 in 2D, 1280x720 per eye in 3D - the measured standards
   * (mono 960x540 ~57-59 fps; stereo 1280x720 ~40 fps, 1:1 per eye). */
  int stereo = c && !strcmp(c->stereo, "sbs");
  int rw = stereo ? 1280 : 960, rh = stereo ? 720 : 540;
  if (c) {
    if (!strcmp(c->render_res, "640x360")) { rw = 640; rh = 360; }
    else if (!strcmp(c->render_res, "960x540")) { rw = 960; rh = 540; }
    else if (!strcmp(c->render_res, "1280x720")) { rw = 1280; rh = 720; }
    else if (!strcmp(c->render_res, "1920x1080")) { rw = 1920; rh = 1080; }
  }
  if (w) *w = rw;
  if (h) *h = rh;
}

float st_config_ipd_m(const st_config_t *c) {
  int s = c ? c->eye_sep : 4;
  if (s < 1) s = 1;
  if (s > 10) s = 10;
  return 0.02f * (float)s;
}
