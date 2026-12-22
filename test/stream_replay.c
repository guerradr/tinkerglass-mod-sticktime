/* Fake ELRS Joy stream server for host tests: publishes 84-byte ELRJ records (ABI v1) on an
 * AF_UNIX socket with a fixed script: center -> sticks moved -> failsafe (one zeroed record,
 * silence) -> recovered. GPL-2.0-only. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

static int64_t mono_us(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (int64_t)ts.tv_sec * 1000000 + ts.tv_nsec / 1000;
}

static void wr_u32(uint8_t *p, uint32_t v) {
  p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static void wr_u64(uint8_t *p, uint64_t v) { wr_u32(p, (uint32_t)v); wr_u32(p + 4, (uint32_t)(v >> 32)); }
static void wr_f32(uint8_t *p, float f) {
  uint32_t u;
  memcpy(&u, &f, 4);
  wr_u32(p, u);
}

static void encode(uint8_t *r, int link_ok, uint32_t seq, int64_t stamp_us, const float ch[16]) {
  memcpy(r, "ELRJ", 4);
  r[4] = 1;
  r[5] = link_ok ? 1 : 0;
  r[6] = 0; r[7] = 0;
  wr_u32(r + 8, seq);
  wr_u64(r + 12, (uint64_t)stamp_us);
  for (int i = 0; i < 16; i++) wr_f32(r + 20 + 4 * i, ch[i]);
}

int main(int argc, char **argv) {
  const char *path = NULL;
  double duration = 3.7;
  double rate = 250.0;
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "--path") && i + 1 < argc) path = argv[++i];
    else if (!strcmp(argv[i], "--duration") && i + 1 < argc) duration = atof(argv[++i]);
    else if (!strcmp(argv[i], "--rate") && i + 1 < argc) rate = atof(argv[++i]);
    else { fprintf(stderr, "usage: stream_replay --path SOCK [--duration SEC] [--rate HZ]\n"); return 2; }
  }
  if (!path) { fprintf(stderr, "stream_replay: --path required\n"); return 2; }
  signal(SIGPIPE, SIG_IGN);
  int lfd = socket(AF_UNIX, SOCK_STREAM, 0);
  if (lfd < 0) { perror("socket"); return 1; }
  int lfl = fcntl(lfd, F_GETFL, 0);
  if (lfl >= 0) fcntl(lfd, F_SETFL, lfl | O_NONBLOCK);
  struct sockaddr_un a;
  memset(&a, 0, sizeof a);
  a.sun_family = AF_UNIX;
  strncpy(a.sun_path, path, sizeof a.sun_path - 1);
  unlink(path);
  if (bind(lfd, (struct sockaddr *)&a, sizeof a) != 0 || listen(lfd, 2) != 0) { perror("bind/listen"); return 1; }
  fprintf(stderr, "stream_replay: listening on %s\n", path);
  fflush(stderr);

  int fd = -1;
  int64_t wait_start = mono_us();
  int64_t start = 0;
  int64_t end = wait_start + (int64_t)(duration * 1e6) + 5000000;
  double period = 1e6 / rate;
  int64_t next = wait_start;
  uint32_t seq = 0;
  int sent = 0, sent_fail = 0;
  int64_t fs_sent_at = -1;
  while (mono_us() < end) {
    if (fd < 0) {
      fd = accept(lfd, NULL, NULL);       /* non-blocking: wait for the client within the deadline */
      if (fd < 0) {
        if (mono_us() >= end) break;
        struct timespec ts = { 0, 5 * 1000000 };
        nanosleep(&ts, NULL);
        continue;
      }
      start = mono_us();
      end = start + (int64_t)(duration * 1e6);
      next = start;
    }
    int64_t now = mono_us();
    if (now < next) {
      struct timespec ts = { 0, (long)((next - now) * 1000) };
      nanosleep(&ts, NULL);
      continue;
    }
    next += (int64_t)period;
    if (next < now - (int64_t)(2 * period)) next = now + (int64_t)period;
    double t = (double)(now - start) / 1e6;
    float ch[16] = { 0 };
    int link_ok = 1, emit = 1;
    if (t < 2.0) {
      if (t >= 1.0) {
        ch[0] = 0.5f; ch[1] = 0.25f; ch[2] = 0.25f; ch[3] = -0.5f;
      }
      ch[4] = -1.0f; ch[5] = 1.0f; ch[6] = -1.0f; ch[7] = -1.0f;
      ch[8] = -1.0f; ch[9] = -1.0f; ch[10] = -1.0f; ch[11] = -1.0f;
    } else if (fs_sent_at < 0) {
      /* the failsafe publication: one zeroed record, then silence until t = 2.5 s */
      fs_sent_at = now;
      link_ok = 0;
      t = 2.0;
    } else if (now - fs_sent_at < 500000) {
      emit = 0;
    } else {
      ch[0] = 0.5f; ch[1] = 0.25f; ch[2] = 0.25f; ch[3] = -0.5f;
      ch[4] = -1.0f; ch[5] = 1.0f;
    }
    if (!emit) continue;
    uint8_t rec[84];
    encode(rec, link_ok, ++seq, now, ch);
    size_t off = 0;
    while (off < sizeof rec) {
      ssize_t n = send(fd, rec + off, sizeof rec - off, 0);
      if (n <= 0) { break; }
      off += (size_t)n;
    }
    if (off < sizeof rec) { close(fd); fd = -1; continue; }
    sent++;
    if (!link_ok) sent_fail++;
  }
  if (fd >= 0) close(fd);
  close(lfd);
  unlink(path);
  fprintf(stderr, "stream_replay: sent %d records (%d failsafe)\n", sent, sent_fail);
  return 0;
}
