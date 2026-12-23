/* RC input selector: see rc_input.h. GPL-2.0-only. */
#include "rc_input.h"
#include "input_dji.h"

#include <stdlib.h>
#include <string.h>

struct rc_input {
  int dji;              /* 1 = input_dji.c backend, 0 = input_tg.c (ELRS Joy stream) */
  tg_input_t *tg;
  rc_dji_t *dji_in;
};

rc_input_t *rc_input_open(const char *source, const char *stream_path) {
  rc_input_t *in = calloc(1, sizeof *in);
  if (!in) return NULL;
  if (source && !strcmp(source, "dji_rc")) {
    in->dji = 1;
    in->dji_in = rc_dji_open();
    if (!in->dji_in) {
      free(in);
      return NULL;
    }
  } else {
    /* "auto" and "elrs_wifi": the ELRS Joy stream socket. auto stays on ELRS Wi-Fi while no
     * dji_rc backend exists (the stream backend retries if ELRS Joy is not up yet). */
    in->tg = tg_input_open(stream_path);
    if (!in->tg) {
      free(in);
      return NULL;
    }
  }
  return in;
}

void rc_input_close(rc_input_t *in) {
  if (!in) return;
  if (in->tg) tg_input_close(in->tg);
  if (in->dji_in) rc_dji_close(in->dji_in);
  free(in);
}

int rc_input_poll(rc_input_t *in, insrc_t *slot, int64_t now_us) {
  if (!in || !slot) return 0;
  if (in->dji) return rc_dji_poll(in->dji_in, slot, now_us);
  return tg_input_poll(in->tg, slot, now_us);
}

void rc_input_status(const rc_input_t *in, int64_t now_us, tg_input_status_t *out) {
  if (!out) return;
  memset(out, 0, sizeof *out);
  if (!in) return;
  if (in->dji) {
    rc_dji_status(in->dji_in, now_us, out);
    return;
  }
  tg_input_status(in->tg, now_us, out);
}
