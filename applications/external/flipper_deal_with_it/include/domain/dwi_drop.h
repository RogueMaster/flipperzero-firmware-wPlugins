#pragma once

#include <stdint.h>

#define DWI_DROP_MS     600
#define DWI_DROP_FROM_Y (-10)
#define DWI_DROP_TO_Y   4

/* Vertical position of the glasses elapsed_ms after the drop starts: they fall with constant
 * acceleration and stay put once landed. */
int16_t dwi_drop_y(uint32_t elapsed_ms);
