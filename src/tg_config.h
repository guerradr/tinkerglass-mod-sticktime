/* StickTime mod configuration (config/guerradr_sticktime.conf via $TG_CONFIG_FILE).
 * AGPL-3.0-or-later. */
#ifndef TG_CONFIG_H
#define TG_CONFIG_H

#include <stdbool.h>

typedef struct {
  char stereo[8];        /* "off" or "sbs" */
  int eye_sep;           /* 1..10 (x 0.02 m virtual baseline) */
  char render_res[16];   /* "auto", "640x360", "960x540", "1280x720", "1920x1080" */
  char input_source[12]; /* "auto", "elrs_wifi", "dji_rc" (stub) */
} st_config_t;

/* Defaults: stereo off, eye_sep 4, render_res auto (960x540 mono / 1280x720 stereo),
 * input_source auto. */
void st_config_defaults(st_config_t *c);
/* Parse key=value text over the defaults (unknown keys and bad values ignored). */
void st_config_parse(st_config_t *c, const char *text);
/* Read $TG_CONFIG_FILE (or path when given) over the defaults. 1 if the file was read. */
int st_config_load(st_config_t *c, const char *path);
/* True when a and b differ. */
bool st_config_diff(const st_config_t *a, const st_config_t *b);
/* Per-eye render size from render_res ("WxH"). */
void st_config_eye_size(const st_config_t *c, int *w, int *h);
/* Eye baseline in metres from eye_sep (0.02 * eye_sep). */
float st_config_ipd_m(const st_config_t *c);

#endif
