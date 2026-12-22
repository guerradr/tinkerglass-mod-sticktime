/* Read and validate the sticktime frame file (frame_abi.h); optionally write the pixels as a
 * PPM (P6). GPL-2.0-only. */
#include "frame_abi.h"

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "usage: frame_read FILE [out.ppm]\n");
    return 2;
  }
  int fd = open(argv[1], O_RDONLY);
  if (fd < 0) {
    fprintf(stderr, "frame_read: %s: %s\n", argv[1], strerror(errno));
    return 1;
  }
  struct stat st;
  if (fstat(fd, &st) != 0) return 1;
  st_frame_hdr hd;
  if (pread(fd, &hd, sizeof hd, 0) != (ssize_t)sizeof hd) {
    fprintf(stderr, "frame_read: short header\n");
    close(fd);
    return 1;
  }
  if (hd.magic != ST_FRAME_MAGIC || hd.version != ST_FRAME_VERSION || hd.format != ST_FRAME_FORMAT_RGB565) {
    fprintf(stderr, "frame_read: bad header magic=0x%08x version=%u format=%u\n", hd.magic, hd.version, hd.format);
    close(fd);
    return 1;
  }
  uint64_t w = hd.width, h = hd.height;
  uint64_t need = (uint64_t)ST_FRAME_HDR_BYTES + w * h * 2u;
  printf("frame: %ux%u seq=%u flags=0x%x stamp_us=%llu bytes=%lld\n", hd.width, hd.height, hd.seq, hd.flags,
         (unsigned long long)hd.stamp_us, (long long)st.st_size);
  if (w < 16 || h < 16 || w > 4096 || h > 4096 || (uint64_t)st.st_size < need) {
    fprintf(stderr, "frame_read: bad size (need %llu, have %lld)\n", (unsigned long long)need, (long long)st.st_size);
    close(fd);
    return 1;
  }
  if (argc >= 3) {
    uint16_t *px = malloc((size_t)(w * h * 2u));
    if (!px) return 1;
    if (pread(fd, px, (size_t)(w * h * 2u), ST_FRAME_HDR_BYTES) != (ssize_t)(w * h * 2u)) {
      free(px);
      close(fd);
      return 1;
    }
    FILE *f = fopen(argv[2], "wb");
    if (!f) {
      perror("fopen");
      free(px);
      close(fd);
      return 1;
    }
    fprintf(f, "P6\n%u %u\n255\n", (unsigned)w, (unsigned)h);
    for (uint64_t i = 0; i < w * h; i++) {
      uint16_t p = px[i];
      unsigned r = p >> 11, g = (p >> 5) & 63, b = p & 31;
      unsigned char rgb[3] = { (unsigned char)((r << 3) | (r >> 2)), (unsigned char)((g << 2) | (g >> 4)),
                               (unsigned char)((b << 3) | (b >> 2)) };
      fwrite(rgb, 1, 3, f);
    }
    fclose(f);
    free(px);
  }
  close(fd);
  return 0;
}
