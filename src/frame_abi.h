/* ABI between sticktime_sim (GPL-2.0-only) and sticktime_ui (AGPL-3.0-or-later).
 *
 * This file is a pure data-layout definition and carries no license of its own (CC0 / public
 * domain): include it from either program. The frame file is a fixed 40-byte header followed by
 * width * height little-endian RGB565 pixels; it lives in the mod's run dir
 * ($TG_RUN_ROOT/guerradr_sticktime/frame).
 *
 * The sim creates the file and writes each frame: pixels first, then flags and stamp_us, then
 * seq as a release store. The UI reads seq with an acquire load, then the rest of the header and
 * the pixels; a sequence that did not change means the frame is not new.
 */
#ifndef ST_FRAME_ABI_H
#define ST_FRAME_ABI_H

#include <stdint.h>

#define ST_FRAME_MAGIC          0x4D465453u     /* "STFM" (little-endian: 'S','T','F','M') */
#define ST_FRAME_VERSION        1u
#define ST_FRAME_FORMAT_RGB565  0u
#define ST_FRAME_HDR_BYTES      40u

/* Shared-memory transport (device): sticktime_ui allocates a RAM-backed anonymous file (memfd,
 * or a tmpfs file as fallback), sizes it for the frame and maps it; the fd is passed to
 * sticktime_sim as ST_FRAME_FD_NUM (dup2, no close-on-exec) and its number in this environment
 * variable. The sim then maps that fd instead of creating a frame file in the run directory,
 * so publishing frames does not write to flash. The file path is still used by host tests and
 * by direct simulator runs (--video tg without this environment variable). */
#define ST_FRAME_FD_ENV         "STICKTIME_FRAME_FD"
#define ST_FRAME_FD_NUM         99

/* file and directory names inside the mod's run dir */
#define ST_RUN_ID               "guerradr_sticktime"
#define ST_ELRS_RUN_ID          "guerradr_elrs_joy"
#define ST_FRAME_NAME           "frame"
#define ST_KEYS_NAME            "keys.sock"
#define ST_STREAM_NAME          "stream.sock"

/* header flags: what the RC link and the game are doing right now */
#define ST_FRAME_FLAG_LINK_OK   1u      /* fresh ELRS stream records, link_ok = 1 */
#define ST_FRAME_FLAG_FAILSAFE  2u      /* ELRS failsafe (link_ok = 0 or stamp older than 150 ms) */
#define ST_FRAME_FLAG_NO_RC     4u      /* no ELRS stream connected / no record yet */
#define ST_FRAME_FLAG_GAME_ERR  8u      /* the game is showing its error screen */
#define ST_FRAME_FLAG_STEREO_SBS 16u    /* the frame is two eyes side by side: left eye in
                                         * x [0, width/2), right eye in x [width/2, width);
                                         * height is the per-eye height (added in 0.2.0) */

typedef struct {
  uint32_t magic;       /* offset 0: ST_FRAME_MAGIC */
  uint32_t version;     /* 4: ST_FRAME_VERSION */
  uint32_t width;       /* 8: render width in pixels */
  uint32_t height;      /* 12: render height in pixels */
  uint32_t format;      /* 16: ST_FRAME_FORMAT_RGB565 */
  uint32_t seq;         /* 20: incremented on every presented frame (starts at 1) */
  uint32_t flags;       /* 24: ST_FRAME_FLAG_* */
  uint32_t reserved;    /* 28: 0 */
  uint64_t stamp_us;    /* 32: CLOCK_MONOTONIC presentation time, microseconds */
} st_frame_hdr;

/* single-byte keys written by sticktime_ui to $TG_RUN_ROOT/guerradr_sticktime/keys.sock */
#define ST_KEY_UP    'U'
#define ST_KEY_DOWN  'D'
#define ST_KEY_LEFT  'L'
#define ST_KEY_RIGHT 'R'
#define ST_KEY_OK    'O'
#define ST_KEY_BACK  'B'
#define ST_KEY_EXIT  'X'

#endif
