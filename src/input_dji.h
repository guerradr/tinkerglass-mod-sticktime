/* DJI FPV RC 3 input backend: stub interface (input_dji.c). Shares the ELRS snapshot contract
 * (tg_input_status_t / sensor channels in EdgeTX units). GPL-2.0-only. */
#ifndef INPUT_DJI_H
#define INPUT_DJI_H

#include <stdint.h>
#include <stdbool.h>
#include "input.h"
#include "input_tg.h"

typedef struct rc_dji rc_dji_t;

rc_dji_t *rc_dji_open(void);
void rc_dji_close(rc_dji_t *d);
int rc_dji_poll(rc_dji_t *d, insrc_t *slot, int64_t now_us);
void rc_dji_status(const rc_dji_t *d, int64_t now_us, tg_input_status_t *out);

#endif
