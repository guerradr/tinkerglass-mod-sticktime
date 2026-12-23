/* Send key bytes to sticktime_sim's key socket (frame_abi.h ST_KEY_*). GPL-2.0-only. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

int main(int argc, char **argv) {
  if (argc < 3) {
    fprintf(stderr, "usage: key_send KEYS_SOCK BYTES (U D L R O B X)\n");
    return 2;
  }
  struct sockaddr_un a;
  memset(&a, 0, sizeof a);
  a.sun_family = AF_UNIX;
  strncpy(a.sun_path, argv[1], sizeof a.sun_path - 1);
  int ok = 0, fd = -1, last_err = 0;
  for (int i = 0; i < 150 && !ok; i++) {
    fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) { perror("socket"); return 1; }
    if (connect(fd, (struct sockaddr *)&a, sizeof a) == 0) { ok = 1; break; }
    last_err = errno;
    close(fd);
    fd = -1;
    /* the listener is starting / MSYS2 can lag or briefly fail the connect */
    if (last_err == ENOENT || last_err == ECONNREFUSED || last_err == EAGAIN || last_err == EINPROGRESS || last_err == 0) {
      struct timespec ts = { 0, 10 * 1000000 };
      nanosleep(&ts, NULL);
      continue;
    }
    break;
  }
  if (!ok) {
    errno = last_err;
    struct stat st;
    int serr = stat(argv[1], &st) == 0 ? 0 : errno;
    char cwd[512] = "?";
    if (!getcwd(cwd, sizeof cwd)) strcpy(cwd, "?");
    fprintf(stderr, "key_send: connect %s: %s (stat=%d size=%ld mode=%o cwd=%s)\n", argv[1], strerror(last_err),
            serr, serr ? 0L : (long)st.st_size, serr ? 0u : (unsigned)st.st_mode, cwd);
    return 1;
  }
  size_t n = strlen(argv[2]);
  if (send(fd, argv[2], n, 0) != (ssize_t)n) {
    perror("send");
    close(fd);
    return 1;
  }
  close(fd);
  return 0;
}
