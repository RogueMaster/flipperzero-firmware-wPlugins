#include "include/platform/dwi_rng.h"

#include <furi_hal_random.h>

uint32_t dwi_rng_u32(void) {
    return furi_hal_random_get();
}
