/* Host unit test of input_tg.c against stream_replay's scripted ELRS stream:
 * center -> sticks moved (roll +0.5, pitch +0.25, throttle 0.25, yaw -0.5) -> failsafe record
 * (link_ok = 0, silence) -> recovery -> EOF. GPL-2.0-only. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "input_tg.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int64_t mono_us(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (int64_t)ts.tv_sec * 1000000 + ts.tv_nsec / 1000;
}

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "usage: input_tg_test SOCKET\n");
    return 2;
  }
  tg_input_t *t = tg_input_open(argv[1]);
  insrc_t slot;
  memset(&slot, 0, sizeof slot);
  int live_moved = 0, fail_seen = 0, recov_seen = 0, eof_seen = 0, bad = 0;
  int64_t start = mono_us();
  for (int i = 0; i < 8000; i++) {          /* up to 24 s (slow first start after a rebuild) */
    int64_t now = mono_us();
    int live = tg_input_poll(t, &slot, now);
    tg_input_status_t st;
    tg_input_status(t, now, &st);
    if (live) {
      if (slot.kind != INSRC_WIFI || slot.fixed_aetr) {
        fprintf(stderr, "FAIL: slot kind %d fixed_aetr %d\n", (int)slot.kind, (int)slot.fixed_aetr);
        bad = 1;
        break;
      }
      if (slot.ch[0] > 480 && slot.ch[0] < 545 && slot.ch[1] > 224 && slot.ch[1] < 288 &&
          slot.ch[2] < -480 && slot.ch[2] > -545 && slot.ch[3] < -480 && slot.ch[3] > -545)
        live_moved = 1;
      if (fail_seen && live_moved && slot.ch[0] > 480) recov_seen = 1;
    } else if (live_moved && st.failsafe) {
      fail_seen = 1;
    }
    if (live_moved && fail_seen && recov_seen && !st.connected) eof_seen = 1;
    if (live_moved && fail_seen && recov_seen && eof_seen) break;
    if (st.connected && st.error[0]) {
      fprintf(stderr, "FAIL: stream error: %s\n", st.error);
      bad = 1;
      break;
    }
    if (now - start > 24000000) break;
    struct timespec ts = { 0, 3 * 1000000 };  /* 3 ms */
    nanosleep(&ts, NULL);
  }
  tg_input_status_t st;
  memset(&st, 0, sizeof st);
  tg_input_status(t, mono_us(), &st);
  tg_input_close(t);
  printf("input_tg_test: live_moved=%d failsafe=%d recovered=%d eof=%d\n",
         live_moved, fail_seen, recov_seen, eof_seen);
  if (bad || !live_moved || !fail_seen || !recov_seen || !eof_seen) {
    fprintf(stderr, "FAIL: input_tg_test (connected=%d have=%d records=%u error=%s)\n", (int)st.connected,
            (int)st.have_record, st.records, st.error);
    return 1;
  }
  printf("input_tg_test passed\n");
  return 0;
}
