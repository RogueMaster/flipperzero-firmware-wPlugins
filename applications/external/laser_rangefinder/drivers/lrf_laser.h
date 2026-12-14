#pragma once

#include "zb_lm1a_uart.h"

typedef enum {
    LrfLaserOff,
    LrfLaserStarting,
    LrfLaserReady,
    LrfLaserUnavailable,
} LrfLaserPhase;

typedef struct {
    ZbUart uart;
    LrfLaserPhase phase;
    bool synced;
    uint8_t probe_stage;
    uint32_t started, last_probe;
} LrfLaser;

/* Call once before wake/sleep/tick; holds PWREN low without acquiring UART. */
void lrf_laser_init(LrfLaser* laser);
/* Re-entry closes any owned UART before opening a fresh startup cycle. */
bool lrf_laser_wake(LrfLaser* laser, uint32_t baud, uint32_t now);
void lrf_laser_sleep(LrfLaser* laser);
/* Returns true only on the Starting -> Ready transition. Sync/ready use elapsed
 * ticks; measurement_active defers only probes. The first probe is due at ready,
 * then hardware/software/voltage/status are sent at least 80 ms apart, one probe
 * per tick. No startup/probe wait blocks the caller. */
bool lrf_laser_tick(LrfLaser* laser, uint32_t now, bool measurement_active);
bool lrf_laser_start_preview(LrfLaser* laser, uint32_t now, ZbMeasureMode mode);
