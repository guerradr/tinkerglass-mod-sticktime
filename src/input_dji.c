/* DJI FPV Remote Controller 3 input backend: STUB, no hardware-verified reader yet.
 *
 * Status: reports no live source (neutral centers, link_ok = 0), so the UI shows WAITING FOR
 * RC STREAM / the game gets no sticks. The source is selectable as input_source=dji_rc and is
 * explicitly labeled "untested on RC 3 hardware"; it must only ship enabled after a tester with
 * the hardware verifies it (see sticktime/DECISIONS.md, "DJI RC 3 notes").
 *
 * Research notes for the future reader (Riebart/dji-fpv-rc-3, rc3_input/):
 *  - The RC 3 sends 20-byte GFSK frames 0x96 0x14 on /dev/slave_nrf52810_rx (the goggles' nRF
 *    slave); rc3_input/rc3_driver.c reads them by decoding buffers captured with ptrace from
 *    dji_gfsk_agent, or a future backend could read the nRF character device directly.
 *  - Payload bits are 11-bit LSB-first: roll 32:43, pitch 43:54, throttle 54:65, yaw 65:76,
 *    wheel 76:87; sticks 364..1684 with center 1024, throttle rest 364. Switches: frame[19]
 *    low bits (left 3-pos (sw1 & 0x0c) >> 2, left shoulder sw1 & 0x10) and frame[18] & 0x0c
 *    (right 3-pos, return-to-rest in captures).
 *  - Mapping onto this contract: ch[0..3] = roll, pitch, throttle, yaw in EdgeTX units
 *    (-1024..1024; rc3_norm_signed for roll/pitch/yaw, rc3_norm_unit*2048-1024 for throttle),
 *    ch[4..15] = switches (ch[4] l_shoulder, ch[5] r_shoulder, ch[6] l_3pos, ch[7] r_3pos,
 *    ch[8] wheel), stamp_us = CLOCK_MONOTONIC microseconds, link_ok = 1 while a valid stick
 *    frame is younger than TG_FAILSAFE_US (150 ms), then failsafe (zeroed + link_ok = 0).
 *  - Gaps: wheel, right trigger and payload bits 0:31 / 87:127 are not fully decoded upstream,
 *    and the triggers/arm switches were not seen in 0x96 0x14 captures.
 *
 * GPL-2.0-only. */
#include "input_dji.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct rc_dji {
  int unused;
};

rc_dji_t *rc_dji_open(void) { return calloc(1, sizeof(rc_dji_t)); }
void rc_dji_close(rc_dji_t *d) { free(d); }

int rc_dji_poll(rc_dji_t *d, insrc_t *slot, int64_t now_us) {
  (void)d;
  (void)now_us;
  if (slot) slot->present = false;      /* mixer: no live source -> centered, throttle low */
  return 0;
}

void rc_dji_status(const rc_dji_t *d, int64_t now_us, tg_input_status_t *out) {
  (void)d;
  (void)now_us;
  if (!out) return;
  memset(out, 0, sizeof *out);
  out->error[0] = 0;
  snprintf(out->error, sizeof out->error, "%s",
           "dji_rc: stub backend, no hardware-verified reader (untested on RC 3 hardware)");
}
