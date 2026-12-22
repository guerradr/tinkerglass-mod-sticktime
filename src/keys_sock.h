/* Key socket server for sticktime_sim: sticktime_ui connects and writes single-byte keys
 * (ST_KEY_* in frame_abi.h). GPL-2.0-only. */
#ifndef KEYS_SOCK_H
#define KEYS_SOCK_H

typedef struct keys_sock keys_sock_t;

/* Bind the AF_UNIX listening socket at path (replacing a stale file). NULL on failure with err. */
keys_sock_t *keys_sock_open(const char *path, char *err, int errlen);
/* Accept at most one connected ui and drain its bytes into out (up to max). Never blocks.
 * Returns the number of bytes written to out (0 when nothing arrived). */
int keys_sock_poll(keys_sock_t *k, char *out, int max);
/* Close the connection and the listener and unlink the socket file. */
void keys_sock_close(keys_sock_t *k);

#endif
