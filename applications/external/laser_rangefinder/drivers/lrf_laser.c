#include "lrf_laser.h"

#include <string.h>

void lrf_laser_init(LrfLaser* laser) {
    memset(laser, 0, sizeof(*laser));
    laser->phase = LrfLaserOff;
    zb_uart_hold_sleep();
}

void lrf_laser_sleep(LrfLaser* laser) {
    zb_uart_close(&laser->uart);
    laser->phase = LrfLaserOff;
    laser->synced = false;
    laser->probe_stage = 0;
    laser->started = 0;
    laser->last_probe = 0;
}

bool lrf_laser_wake(LrfLaser* laser, uint32_t baud, uint32_t now) {
    lrf_laser_sleep(laser);
    laser->started = now;
    const bool opened = zb_uart_open(&laser->uart, baud);
    laser->phase = opened ? LrfLaserStarting : LrfLaserUnavailable;
    return opened;
}

bool lrf_laser_tick(LrfLaser* laser, uint32_t now, bool measurement_active) {
    if(laser->phase != LrfLaserStarting && laser->phase != LrfLaserReady) return false;

    bool became_ready = false;
    if(!laser->synced && now - laser->started >= furi_ms_to_ticks(150)) {
        zb_uart_sync(&laser->uart);
        laser->synced = true;
    }
    if(laser->phase == LrfLaserStarting && now - laser->started >= furi_ms_to_ticks(400)) {
        laser->phase = LrfLaserReady;
        laser->probe_stage = 1;
        /* The first probe is immediately due, including near tick wraparound. */
        laser->last_probe = now - furi_ms_to_ticks(80);
        became_ready = true;
    }
    if(laser->probe_stage && !measurement_active &&
       now - laser->last_probe >= furi_ms_to_ticks(80)) {
        laser->last_probe = now;
        switch(laser->probe_stage++) {
        case 1:
            zb_uart_read_hardware(&laser->uart);
            break;
        case 2:
            zb_uart_read_software(&laser->uart);
            break;
        case 3:
            zb_uart_read_voltage(&laser->uart);
            break;
        default:
            zb_uart_read_status(&laser->uart);
            laser->probe_stage = 0;
            break;
        }
    }
    return became_ready;
}

bool lrf_laser_start_preview(LrfLaser* laser, uint32_t now, ZbMeasureMode mode) {
    /* Ready is also the hardware-probe tick. Leave one full command interval
     * after the final probe, including when the dispatcher ran late. */
    if(laser->phase != LrfLaserReady || laser->probe_stage ||
       now - laser->last_probe < furi_ms_to_ticks(80))
        return false;
    zb_uart_measure_mode(&laser->uart, mode);
    return true;
}
