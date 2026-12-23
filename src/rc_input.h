/* RC input selector for sticktime_sim: one input contract (the ELRS Joy stream snapshot type
 * tg_input_status_t, channels in EdgeTX units) with selectable backends. "auto" and "elrs_wifi"
 * use the ELRS Joy stream socket backend (input_tg.c); "dji_rc" uses the stub backend
 * (input_dji.c: neutral snapshot, link_ok = 0 until a hardware-verified reader exists).
 * GPL-2.0-only. */
#ifndef RC_INPUT_H
#define RC_INPUT_H

#include <stdbool.h>
#include <stdint.h>
#include "input.h"
#include "input_tg.h"

typedef struct rc_input rc_input_t;

/* source: "auto" (NULL/empty/anything unknown = auto), "elrs_wifi", "dji_rc".
 * stream_path: passed to the ELRS backend (NULL = $TG_RUN_ROOT/guerradr_elrs_joy/stream.sock). */
rc_input_t *rc_input_open(const char *source, const char *stream_path);
void rc_input_close(rc_input_t *in);
/* Non-blocking: drains the backend, updates the host mixer slot; 1 when the slot is live. */
int rc_input_poll(rc_input_t *in, insrc_t *slot, int64_t now_us);
/* Link state of the selected backend (segments: connected, have_record, link_ok, failsafe, ...). */
void rc_input_status(const rc_input_t *in, int64_t now_us, tg_input_status_t *out);

#endif
