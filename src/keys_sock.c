/* Key socket server: see keys_sock.h. GPL-2.0-only. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "keys_sock.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

struct keys_sock {
  int lfd;
  int cfd;
  char path[512];
};

static void set_nonblock(int fd) {
  int fl = fcntl(fd, F_GETFL, 0);
  if (fl >= 0) fcntl(fd, F_SETFL, fl | O_NONBLOCK);
}

keys_sock_t *keys_sock_open(const char *path, char *err, int errlen) {
  keys_sock_t *k = calloc(1, sizeof *k);
  if (!k) {
    if (err && errlen > 0) snprintf(err, (size_t)errlen, "out of memory");
    return NULL;
  }
  k->lfd = k->cfd = -1;
  if (!path || !*path) {
    if (err && errlen > 0) snprintf(err, (size_t)errlen, "empty key socket path");
    free(k);
    return NULL;
  }
  strncpy(k->path, path, sizeof k->path - 1);
  int fd = socket(AF_UNIX, SOCK_STREAM, 0);
  if (fd < 0) {
    if (err && errlen > 0) snprintf(err, (size_t)errlen, "keys socket: %s", strerror(errno));
    free(k);
    return NULL;
  }
  set_nonblock(fd);
  unlink(k->path);
  struct sockaddr_un a;
  memset(&a, 0, sizeof a);
  a.sun_family = AF_UNIX;
  if (strlen(k->path) >= sizeof a.sun_path) {
    if (err && errlen > 0) snprintf(err, (size_t)errlen, "key socket path too long");
    close(fd);
    free(k);
    return NULL;
  }
  strncpy(a.sun_path, k->path, sizeof a.sun_path - 1);
  if (bind(fd, (struct sockaddr *)&a, sizeof a) != 0 || listen(fd, 2) != 0) {
    if (err && errlen > 0) snprintf(err, (size_t)errlen, "keys socket bind: %s", strerror(errno));
    close(fd);
    free(k);
    return NULL;
  }
  /* only the UI (same uid) may inject keys: not world-writable */
  chmod(k->path, 0600);
  k->lfd = fd;
  return k;
}

int keys_sock_poll(keys_sock_t *k, char *out, int max) {
  if (!k || !out || max <= 0) return 0;
  if (k->lfd < 0) return 0;
  /* accept new connections; keep only the newest (one ui at a time) */
  for (;;) {
    int c = accept(k->lfd, NULL, NULL);
    if (c < 0) break;
    set_nonblock(c);
    if (k->cfd >= 0) close(k->cfd);
    k->cfd = c;
  }
  if (k->cfd < 0) return 0;
  ssize_t n = recv(k->cfd, out, (size_t)max, 0);
  if (n > 0) return (int)n;
  if (n == 0 || (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) {
    close(k->cfd);
    k->cfd = -1;
  }
  return 0;
}

void keys_sock_close(keys_sock_t *k) {
  if (!k) return;
  if (k->cfd >= 0) close(k->cfd);
  if (k->lfd >= 0) close(k->lfd);
  if (k->path[0]) unlink(k->path);
  free(k);
}
