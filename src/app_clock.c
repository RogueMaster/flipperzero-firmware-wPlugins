#include "app_clock.h"

static uint32_t fallback_now(void) {
    return 0;
}

static uint32_t fallback_ms_to_ticks(uint32_t ms) {
    return ms;
}

static AppClockNowFn clock_now = fallback_now;
static AppClockMsToTicksFn clock_ms_to_ticks = fallback_ms_to_ticks;

void app_clock_set(AppClockNowFn now, AppClockMsToTicksFn ms_to_ticks) {
    if (now && ms_to_ticks) {
        clock_now = now;
        clock_ms_to_ticks = ms_to_ticks;
    }
}

uint32_t app_clock_now(void) {
    return clock_now();
}

uint32_t app_clock_ms_to_ticks(uint32_t ms) {
    return clock_ms_to_ticks(ms);
}

uint32_t app_clock_elapsed(uint32_t start) {
    return app_clock_now() - start;
}
