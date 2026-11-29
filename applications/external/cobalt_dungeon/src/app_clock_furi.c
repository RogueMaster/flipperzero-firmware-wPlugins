#include <furi.h>
#include "app_clock.h"

static uint32_t furi_now(void) {
    return furi_get_tick();
}

static uint32_t furi_clock_ms_to_ticks(uint32_t ms) {
    return furi_ms_to_ticks(ms);
}

void app_clock_furi_init(void) {
    app_clock_set(furi_now, furi_clock_ms_to_ticks);
}
