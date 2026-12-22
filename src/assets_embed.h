/* Game files and fonts compiled into sticktime_sim by tools/embed_assets.py. GPL-2.0-only. */
#ifndef ASSETS_EMBED_H
#define ASSETS_EMBED_H

#include <stddef.h>

typedef struct {
  const char *rel;              /* path below the base directory, e.g. "sd/SCRIPTS/TOOLS/StickTime.lua" */
  const unsigned char *data;
  unsigned int len;
} st_embed_file_t;

extern const st_embed_file_t st_embed_files[];
extern const unsigned int st_embed_file_count;
extern const char st_embed_tag[];   /* sha256 hex of all embedded files */

#endif
