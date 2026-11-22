#pragma once

#include <stdint.h>

typedef uint32_t (*AppClockNowFn)(void);
typedef uint32_t (*AppClockMsToTicksFn)(uint32_t ms);

void app_clock_set(AppClockNowFn now, AppClockMsToTicksFn ms_to_ticks);
void app_clock_furi_init(void);
uint32_t app_clock_now(void);
uint32_t app_clock_ms_to_ticks(uint32_t ms);
uint32_t app_clock_elapsed(uint32_t start);
