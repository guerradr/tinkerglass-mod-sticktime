/* ELRS Joy stream client: see input_tg.h. GPL-2.0-only.
 *
 * The wire format is the frozen ELRS Joy ABI v1 (HANDOFF.md / mod/src/joy_wire.h):
 *   0  magic 'E' 'L' 'R' 'J'   4 version=1   5 flags (bit0 link_ok)   6 reserved u16
 *   8  seq u32 LE   12 stamp_us u64 LE (CLOCK_MONOTONIC)   20 ch[16] float32 LE
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "input_tg.h"
#include "frame_abi.h"

#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#define TG_REC_BYTES 84
#define TG_FAILSAFE_US 150000
#define TG_RETRY_US 300000

struct tg_input {
  char path[512];
  int fd;
  int64_t retry_at_us;
  uint8_t buf[TG_REC_BYTES];
  int buf_len;
  bool have;             /* a record was decoded since the last connect */
  bool link_ok;          /* link_ok flag of the latest record */
  uint32_t seq;
  uint64_t stamp_us;
  float ch[16];
  uint32_t records;
  char error[96];
};

static uint32_t rd_u32(const uint8_t *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint64_t rd_u64(const uint8_t *p) {
  return (uint64_t)rd_u32(p) | ((uint64_t)rd_u32(p + 4) << 32);
}
static float rd_f32(const uint8_t *p) {
  uint32_t u = rd_u32(p);
  float f;
  memcpy(&f, &u, sizeof f);
  return f;
}

static int16_t chan_axis(float c) {
  if (!(c == c)) c = 0.0f;                       /* NaN -> center */
  long v = lroundf(c * 1024.0f);
  return (int16_t)(v < -1024 ? -1024 : v > 1024 ? 1024 : v);
}
static int16_t chan_throttle(float c) {
  if (!(c == c)) c = 0.0f;
  long v = lroundf(c * 2048.0f - 1024.0f);       /* 0.0 -> low (-1024), 1.0 -> full (+1024) */
  return (int16_t)(v < -1024 ? -1024 : v > 1024 ? 1024 : v);
}

static int connect_stream(tg_input_t *t, int64_t now_us) {
  t->retry_at_us = now_us + TG_RETRY_US;
  int fd = socket(AF_UNIX, SOCK_STREAM, 0);
  if (fd < 0) {
    snprintf(t->error, sizeof t->error, "socket: %s", strerror(errno));
    return -1;
  }
  int fl = fcntl(fd, F_GETFL, 0);
  if (fl >= 0) fcntl(fd, F_SETFL, fl | O_NONBLOCK);
  struct sockaddr_un a;
  memset(&a, 0, sizeof a);
  a.sun_family = AF_UNIX;
  if (strlen(t->path) >= sizeof a.sun_path) {
    snprintf(t->error, sizeof t->error, "stream path too long");
    close(fd);
    return -1;
  }
  strncpy(a.sun_path, t->path, sizeof a.sun_path - 1);
  if (connect(fd, (struct sockaddr *)&a, sizeof a) != 0) {
    int e = errno;
    if (e != EINPROGRESS && e != EAGAIN) {
      snprintf(t->error, sizeof t->error, "connect: %s", strerror(e));
      close(fd);
      return -1;
    }
  }
  t->fd = fd;
  t->buf_len = 0;
  t->have = false;
  t->link_ok = false;
  t->seq = 0;
  t->stamp_us = 0;
  t->error[0] = 0;
  return 0;
}

static void drop_stream(tg_input_t *t, int64_t now_us, const char *why) {
  if (t->fd >= 0) close(t->fd);
  t->fd = -1;
  t->buf_len = 0;
  t->have = false;
  t->link_ok = false;
  t->retry_at_us = now_us + TG_RETRY_US;
  if (why) snprintf(t->error, sizeof t->error, "%s", why);
}

tg_input_t *tg_input_open(const char *path) {
  tg_input_t *t = calloc(1, sizeof *t);
  if (!t) return NULL;
  t->fd = -1;
  if (path && *path) {
    strncpy(t->path, path, sizeof t->path - 1);
  } else {
    const char *root = getenv("TG_RUN_ROOT");
    if (!root || !*root) root = ".";
    snprintf(t->path, sizeof t->path, "%s/" ST_ELRS_RUN_ID "/" ST_STREAM_NAME, root);
  }
  return t;
}

void tg_input_close(tg_input_t *t) {
  if (!t) return;
  if (t->fd >= 0) close(t->fd);
  free(t);
}

/* Decode one record into the latest snapshot. Returns 1 for an ABI v1 ELRJ record. */
static int decode_record(tg_input_t *t, const uint8_t *rec) {
  if (rec[0] != 'E' || rec[1] != 'L' || rec[2] != 'R' || rec[3] != 'J') {
    snprintf(t->error, sizeof t->error, "stream ABI mismatch: bad magic (expected ELRJ, ELRS Joy ABI v1)");
    return 0;
  }
  if (rec[4] != 1) {
    snprintf(t->error, sizeof t->error, "stream ABI mismatch: version %u (expected 1)", (unsigned)rec[4]);
    return 0;
  }
  t->seq = rd_u32(rec + 8);
  t->stamp_us = rd_u64(rec + 12);
  t->link_ok = (rec[5] & 1u) != 0;
  for (int i = 0; i < 16; i++) t->ch[i] = rd_f32(rec + 20 + 4 * i);
  t->have = true;
  t->records++;
  t->error[0] = 0;
  return 1;
}

int tg_input_poll(tg_input_t *t, insrc_t *slot, int64_t now_us) {
  if (!slot) return 0;
  slot->kind = INSRC_WIFI;
  slot->fixed_aetr = false;
  snprintf(slot->name, sizeof slot->name, "ELRS Joy");
  if (!t) {
    slot->present = false;
    return 0;
  }
  if (t->fd < 0) {
    if (now_us >= t->retry_at_us) connect_stream(t, now_us);
    if (t->fd < 0) {
      slot->present = false;
      return 0;
    }
  }
  for (;;) {
    ssize_t n = recv(t->fd, t->buf + t->buf_len, (size_t)(TG_REC_BYTES - t->buf_len), 0);
    if (n > 0) {
      t->buf_len += (int)n;
      if (t->buf_len == TG_REC_BYTES) {
        int ok = decode_record(t, t->buf);
        t->buf_len = 0;
        if (!ok) {
          drop_stream(t, now_us, NULL);
          break;
        }
      }
      continue;
    }
    if (n == 0) {
      drop_stream(t, now_us, "stream closed");
      break;
    }
    if (errno == EINTR) continue;
    if (errno == EAGAIN || errno == EWOULDBLOCK) break;
    snprintf(t->error, sizeof t->error, "read: %s", strerror(errno));
    drop_stream(t, now_us, NULL);
    break;
  }
  if (t->fd < 0) {
    slot->present = false;
    return 0;
  }
  int64_t age = now_us - (int64_t)t->stamp_us;
  bool fresh = t->have && t->link_ok && age <= TG_FAILSAFE_US;
  if (!fresh) {
    slot->present = false;          /* mixer: no live source -> sticks centered, throttle low */
    return 0;
  }
  int16_t ch[INPUT_CH];
  for (int i = 0; i < 16; i++) ch[i] = i == 2 ? chan_throttle(t->ch[i]) : chan_axis(t->ch[i]);
  if (!slot->present) {
    slot->present = true;
    slot->nch = INPUT_CH;
  }
  insrc_update(slot, ch, INPUT_CH, now_us);
  return 1;
}

void tg_input_status(const tg_input_t *t, int64_t now_us, tg_input_status_t *out) {
  memset(out, 0, sizeof *out);
  if (!t) return;
  out->connected = t->fd >= 0;
  out->have_record = t->have;
  out->seq = t->seq;
  out->records = t->records;
  snprintf(out->error, sizeof out->error, "%s", t->error);
  int64_t age = t->have ? now_us - (int64_t)t->stamp_us : 0;
  if (age < 0) age = 0;
  out->age_us = age;
  out->link_ok = t->have && t->link_ok && age <= TG_FAILSAFE_US;
  out->failsafe = t->have && !out->link_ok;
}
