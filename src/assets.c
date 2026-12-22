/* Extract the embedded StickTime game files and fonts into the base directory when missing or
 * stale. GPL-2.0-only. */
#include "assets_embed.h"
#include "plat.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Returns 0 when every embedded file is present in base with the expected size, -1 otherwise. */
static int all_present(const char *base) {
  for (unsigned int i = 0; i < st_embed_file_count; i++) {
    char path[1024];
    plat_stat_t st;
    if (snprintf(path, sizeof path, "%s/%s", base, st_embed_files[i].rel) >= (int)sizeof path) return -1;
    if (plat_stat(path, &st) != 0 || !st.exists || st.is_dir || st.size != (int64_t)st_embed_files[i].len)
      return -1;
  }
  return 0;
}

int assets_ensure(const char *base) {
  char tag_path[1024], tag[80] = "";
  if (snprintf(tag_path, sizeof tag_path, "%s/.assets-tag", base) >= (int)sizeof tag_path) return -1;
  size_t tn = 0;
  char *old = plat_read_file(tag_path, &tn, sizeof tag - 1);
  if (old) {
    memcpy(tag, old, tn < sizeof tag - 1 ? tn : sizeof tag - 1);
    tag[tn < sizeof tag - 1 ? tn : sizeof tag - 1] = 0;
    free(old);
  }
  if (!strcmp(tag, st_embed_tag) && all_present(base) == 0) return 0;
  plat_mkdirs(base);
  for (unsigned int i = 0; i < st_embed_file_count; i++) {
    char path[1024], dir[1024];
    if (snprintf(path, sizeof path, "%s/%s", base, st_embed_files[i].rel) >= (int)sizeof path) return -1;
    plat_strlcpy(dir, path, sizeof dir);
    char *slash = strrchr(dir, '/');
    if (slash) {
      *slash = 0;
      if (slash != dir && plat_mkdirs(dir) != 0) return -1;
    }
    if (plat_write_file_atomic(path, st_embed_files[i].data, st_embed_files[i].len) != 0) return -1;
  }
  /* README files shipped next to the game must not be overwritten in a user's run dir? They are
   * part of the embedded set and small; the tag write below marks the tree complete. */
  if (plat_write_file_atomic(tag_path, st_embed_tag, strlen(st_embed_tag)) != 0) return -1;
  return 0;
}
