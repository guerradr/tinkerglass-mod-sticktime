/* Battery pack MCU temperature from the goggles' DUSS7F blackbox log.
 * AGPL-3.0-or-later (part of sticktime_ui). */
#ifndef ST_MCU_TEMP_H
#define ST_MCU_TEMP_H

#include <stddef.h>

#define ST_MCU_TEMP_UNSET (-32768)
#define ST_MCU_TEMP_TAIL (256u * 1024u)

/* Parse the newest complete DUSS7F "real_soc:...temperature:<tenths C>" line in buf.
 * The buffer is modified in place (embedded NULs replaced, trailing partial line cut).
 * Returns 1 and writes tenths of a degree C to *c10 when a valid value is found. */
int st_mcu_temp_parse(char *buf, size_t len, int *c10);

/* Read the last ST_MCU_TEMP_TAIL bytes of path and parse the newest temperature.
 * Returns 1 with *c10 set, or 0 when the file is missing/unreadable or has no value. */
int st_mcu_temp_read(const char *path, int *c10);

#endif
