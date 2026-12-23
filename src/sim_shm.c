/* Frame file for sticktime_ui: see sim_shm.h. GPL-2.0-only (part of sticktime_sim). */
#include "sim_shm.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

struct sim_shm {
  int fd;
  uint8_t *map;
  size_t len;
  uint32_t w, h;
  uint32_t seq;
  char path[512];
};

sim_shm_t *sim_shm_create(const char *path, int w, int h, char *err, int errlen) {
  if (!path || !*path || w <= 0 || h <= 0 || w > 4096 || h > 4096) {
    if (err && errlen > 0) snprintf(err, (size_t)errlen, "bad frame file path or size");
    return NULL;
  }
  size_t len = (size_t)ST_FRAME_HDR_BYTES + (size_t)w * (size_t)h * 2u;
  int fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0600);
  if (fd < 0) {
    if (err && errlen > 0) snprintf(err, (size_t)errlen, "can't create %s: %s", path, strerror(errno));
    return NULL;
  }
  if (ftruncate(fd, (off_t)len) != 0) {
    if (err && errlen > 0) snprintf(err, (size_t)errlen, "can't size %s: %s", path, strerror(errno));
    close(fd);
    return NULL;
  }
  void *m = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  if (m == MAP_FAILED) {
    if (err && errlen > 0) snprintf(err, (size_t)errlen, "can't map %s: %s", path, strerror(errno));
    close(fd);
    return NULL;
  }
  sim_shm_t *s = calloc(1, sizeof *s);
  if (!s) {
    munmap(m, len);
    close(fd);
    if (err && errlen > 0) snprintf(err, (size_t)errlen, "out of memory");
    return NULL;
  }
  s->fd = fd;
  s->map = m;
  s->len = len;
  s->w = (uint32_t)w;
  s->h = (uint32_t)h;
  strncpy(s->path, path, sizeof s->path - 1);
  st_frame_hdr *hd = (st_frame_hdr *)s->map;
  hd->version = ST_FRAME_VERSION;
  hd->width = (uint32_t)w;
  hd->height = (uint32_t)h;
  hd->format = ST_FRAME_FORMAT_RGB565;
  hd->seq = 0;
  hd->flags = 0;
  hd->reserved = 0;
  hd->stamp_us = 0;
  __atomic_store_n(&hd->magic, ST_FRAME_MAGIC, __ATOMIC_RELEASE);
  return s;
}

sim_shm_t *sim_shm_create_fd(int fd, int w, int h, char *err, int errlen) {
  if (fd < 0 || w <= 0 || h <= 0 || w > 4096 || h > 4096) {
    if (err && errlen > 0) snprintf(err, (size_t)errlen, "bad frame fd or size");
    return NULL;
  }
  size_t len = (size_t)ST_FRAME_HDR_BYTES + (size_t)w * (size_t)h * 2u;
  struct stat st;
  if (fstat(fd, &st) != 0) {
    if (err && errlen > 0) snprintf(err, (size_t)errlen, "can't stat frame fd: %s", strerror(errno));
    return NULL;
  }
  if ((size_t)st.st_size < len && ftruncate(fd, (off_t)len) != 0) {
    if (err && errlen > 0) snprintf(err, (size_t)errlen, "can't size frame fd: %s", strerror(errno));
    return NULL;
  }
  void *m = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  if (m == MAP_FAILED) {
    if (err && errlen > 0) snprintf(err, (size_t)errlen, "can't map frame fd: %s", strerror(errno));
    return NULL;
  }
  sim_shm_t *s = calloc(1, sizeof *s);
  if (!s) {
    munmap(m, len);
    if (err && errlen > 0) snprintf(err, (size_t)errlen, "out of memory");
    return NULL;
  }
  s->fd = fd;
  s->map = m;
  s->len = len;
  s->path[0] = 0;                 /* no path: never unlink */
  s->w = (uint32_t)w;
  s->h = (uint32_t)h;
  st_frame_hdr *hd = (st_frame_hdr *)s->map;
  hd->version = ST_FRAME_VERSION;
  hd->width = (uint32_t)w;
  hd->height = (uint32_t)h;
  hd->format = ST_FRAME_FORMAT_RGB565;
  hd->seq = 0;
  hd->flags = 0;
  hd->reserved = 0;
  hd->stamp_us = 0;
  __atomic_store_n(&hd->magic, ST_FRAME_MAGIC, __ATOMIC_RELEASE);
  return s;
}

void sim_shm_present(sim_shm_t *s, const uint16_t *fb, uint32_t flags, int64_t stamp_us) {
  if (!s || !fb) return;
  st_frame_hdr *hd = (st_frame_hdr *)s->map;
  uint16_t *px = (uint16_t *)(s->map + ST_FRAME_HDR_BYTES);
  memcpy(px, fb, (size_t)s->w * (size_t)s->h * 2u);
  hd->flags = flags;
  hd->stamp_us = (uint64_t)stamp_us;
  uint32_t seq = s->seq + 1u;
  __atomic_store_n(&hd->seq, seq, __ATOMIC_RELEASE);
  s->seq = seq;
}

void sim_shm_close(sim_shm_t *s) {
  if (!s) return;
  if (s->map) munmap(s->map, s->len);
  if (s->fd >= 0) close(s->fd);
  if (s->path[0]) unlink(s->path);
  free(s);
}
