/* ELRS Joy RC snapshot stream client for sticktime_sim.
 * Reads 84-byte ELRJ records (ABI v1, HANDOFF.md of the ELRS Joy mod) from
 * $TG_RUN_ROOT/guerradr_elrs_joy/stream.sock and publishes the latest snapshot into the host's
 * mixer as a "wifi" source (channels in EdgeTX units). GPL-2.0-only. */
#ifndef INPUT_TG_H
#define INPUT_TG_H

#include <stdint.h>
#include <stdbool.h>
#include "input.h"

typedef struct tg_input tg_input_t;

typedef struct {
  bool connected;     /* the stream socket is open */
  bool have_record;   /* at least one valid record since the last connect */
  bool link_ok;       /* stream link_ok AND the snapshot is fresh (<= 150 ms) */
  bool failsafe;      /* had a link, now link_ok = 0 or stale */
  uint32_t seq;       /* seq of the latest decoded record */
  uint32_t records;   /* valid records decoded since start */
  int64_t age_us;     /* now - stamp_us of the latest record (0 when unknown) */
  char error[96];     /* last ABI/connect diagnostic, "" when none */
} tg_input_status_t;

/* path: the stream socket (NULL = $TG_RUN_ROOT/guerradr_elrs_joy/stream.sock, else
 * /data/tinkerglass/run/guerradr_elrs_joy/stream.sock). Never fails hard: a missing daemon is
 * simply retried every ~300 ms. */
tg_input_t *tg_input_open(const char *path);
void tg_input_close(tg_input_t *t);
/* Poll non-blocking, drain all complete records, keep the latest, and update the mixer slot.
 * fresh (link_ok + age <= 150 ms) -> insrc_update(); failsafe -> slot->present = false so the
 * mixer reports no live source (sticks centered, throttle low). Returns 1 if the slot is live. */
int tg_input_poll(tg_input_t *t, insrc_t *slot, int64_t now_us);
void tg_input_status(const tg_input_t *t, int64_t now_us, tg_input_status_t *out);

#endif
