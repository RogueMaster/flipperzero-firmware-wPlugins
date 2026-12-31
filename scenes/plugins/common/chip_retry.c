#include "chip_retry.h"

#define MIN_ATTEMPTS 5
#define MIN_TIME_MS  1500

bool chip_is_stuck(ChipRetry* retry, size_t position) {
    uint32_t now = furi_get_tick();
    if(retry->attempts == 0 || position != retry->position) {
        *retry = (ChipRetry){.position = position, .start = now};
    }
    retry->attempts++;
    return retry->attempts >= MIN_ATTEMPTS && now - retry->start >= furi_ms_to_ticks(MIN_TIME_MS);
}
