/* Video backend "tg" for sticktime_sim: publishes each frame into the frame file that
 * sticktime_ui presents with tg_ui. GPL-2.0-only. */
#ifndef VIDEO_TG_H
#define VIDEO_TG_H

#include "video.h"

/* Frame-file backend of the sticktime-pi port: see video_tg.c. GPL-2.0-only. */
video_t *video_tg_open(const video_config_t *c, video_info_t *info, char *err, int errlen);

/* Set the ST_FRAME_FLAG_* bits stored in the next presented frame header. */
void video_tg_set_status(video_t *v, uint32_t flags);

#endif
