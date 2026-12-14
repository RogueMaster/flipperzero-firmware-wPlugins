#pragma once
#include <gui/canvas.h>

typedef enum {
    HardwareInfo,
    HardwareUart,
    HardwareModule,
    HardwareTest,
    HardwareLed,
    HardwarePower,
    HardwarePageCount
} HardwarePage;
typedef enum {
    HardwarePowerNoAction,
    HardwarePowerOn,
    HardwarePowerOff
} HardwarePowerAction;

typedef struct {
    uint32_t flash, psram, heap, min_heap, free_psram, uptime;
    uint32_t sent, received, crc, timeouts, reconnects, dropped, uart_errors;
    uint32_t module_rx, module_tx, module_frames, module_crc, expired, sessions;
    uint32_t ping_ms;
    uint8_t reset, major, minor, patch, activity, tests, passed;
    HardwarePage page;
    HardwarePowerAction power_action, power_confirmation;
    bool visible, linked, connected_before, capable, module_valid, have_ping, test_waiting;
    bool led_capable, led_waiting, led_requested;
    bool power_requested, power_enabled, power_owned, power_usb;
} HardwareView;

void hardware_view_draw(Canvas* canvas, const HardwareView* view);
void hardware_view_mascot(Canvas* canvas, int x, int y);
