/* The frame file sticktime_sim publishes to sticktime_ui: see frame_abi.h.
 * GPL-2.0-only (part of sticktime_sim). */
#ifndef SIM_SHM_H
#define SIM_SHM_H

#include <stdint.h>
#include "frame_abi.h"

typedef struct sim_shm sim_shm_t;

/* Create (or truncate) the frame file at path with a w x h RGB565 pixel area and fill the
 * header. NULL on failure with a message in err. */
sim_shm_t *sim_shm_create(const char *path, int w, int h, char *err, int errlen);
/* Map a pre-sized shared-memory frame fd (e.g. a memfd from sticktime_ui): no file is created
 * or unlinked; fill the header. NULL on failure with a message in err. */
sim_shm_t *sim_shm_create_fd(int fd, int w, int h, char *err, int errlen);
/* Publish one frame: copies the RGB565 pixels, sets flags and stamp_us, then bumps seq (release). */
void sim_shm_present(sim_shm_t *s, const uint16_t *fb, uint32_t flags, int64_t stamp_us);
/* Unmap, close and unlink the frame file. */
void sim_shm_close(sim_shm_t *s);

#endif
