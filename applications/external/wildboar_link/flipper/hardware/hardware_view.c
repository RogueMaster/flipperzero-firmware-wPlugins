#include "hardware_view.h"
#include <stdio.h>
#include "../../protocol/shared/link_build.h"

__attribute__((used)) static const char build_id[] = "WBL:flipper-f7:" LINK_BUILD_VERSION;

static const char* reset_name(uint8_t reset) {
    switch(reset) {
    case 1:
        return "Power on";
    case 2:
        return "External";
    case 3:
        return "Software";
    case 4:
        return "Panic";
    case 5:
        return "IRQ watchdog";
    case 6:
        return "Task watchdog";
    case 7:
        return "Watchdog";
    case 8:
        return "Deep sleep";
    case 9:
        return "Brownout";
    case 10:
        return "SDIO";
    default:
        return "Unknown";
    }
}

static const char* result(uint8_t tests, uint8_t passed, uint8_t bit) {
    if(!(tests & bit)) return "--";
    return passed & bit ? "PASS" : "FAIL";
}

void hardware_view_mascot(Canvas* canvas, int x, int y) {
    static const uint16_t rows[] = {
        0x0300,
        0x0780,
        0x1fc0,
        0x3ff0,
        0x7dfc,
        0x7ffe,
        0xffda,
        0xfffe,
        0x7ff8,
        0x3ff0,
        0x36c0,
        0x20c0};
    for(unsigned row = 0; row < sizeof(rows) / sizeof(rows[0]); ++row) {
        for(unsigned col = 0; col < 16; ++col) {
            if(rows[row] & (UINT16_C(0x8000) >> col)) canvas_draw_dot(canvas, x + col, y + row);
        }
    }
}

void hardware_view_draw(Canvas* canvas, const HardwareView* view) {
    static const char* const titles[] = {
        "Hardware", "Flipper UART", "Module UART", "Self-test", "Module LED", "GPIO 5V"};
    char line[40];
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 10, titles[view->page]);
    for(unsigned page = 0; page < HardwarePageCount; ++page) {
        const unsigned x = 99 + 5 * page;
        if(page == view->page)
            canvas_draw_box(canvas, x, 4, 3, 3);
        else
            canvas_draw_dot(canvas, x + 1, 5);
    }
    canvas_set_font(canvas, FontSecondary);
    const char* controls = "< >: Page   Back";
    switch(view->page) {
    case HardwareInfo:
        if(view->linked) {
            if(view->module_valid) {
                snprintf(
                    line,
                    sizeof(line),
                    "ESP32-S3  FW %u.%u.%u",
                    view->major,
                    view->minor,
                    view->patch);
            } else {
                snprintf(line, sizeof(line), "ESP32-S3 connected");
            }
            canvas_draw_str(canvas, 2, 21, line);
            snprintf(
                line,
                sizeof(line),
                "Flash %luM  PSRAM %luM",
                (unsigned long)(view->flash >> 20),
                (unsigned long)(view->psram >> 20));
            canvas_draw_str(canvas, 2, 31, line);
            snprintf(
                line,
                sizeof(line),
                "Heap %lu KB  Up %lu s",
                (unsigned long)(view->heap >> 10),
                (unsigned long)view->uptime);
            canvas_draw_str(canvas, 2, 41, line);
            if(view->module_valid) {
                snprintf(line, sizeof(line), "Reset: %s", reset_name(view->reset));
                canvas_draw_str(canvas, 2, 51, line);
            }
        } else {
            canvas_draw_str(canvas, 2, 32, "Module disconnected");
            snprintf(line, sizeof(line), "App %s", build_id + sizeof("WBL:flipper-f7:") - 1);
            canvas_draw_str(canvas, 2, 45, line);
        }
        break;
    case HardwareUart:
        canvas_draw_str(canvas, 2, 20, "WBLP 1  UART 115200");
        snprintf(
            line,
            sizeof(line),
            "TX %lu  RX %lu",
            (unsigned long)view->sent,
            (unsigned long)view->received);
        canvas_draw_str(canvas, 2, 30, line);
        snprintf(
            line,
            sizeof(line),
            "CRC %lu  Drop %lu  Err %lu",
            (unsigned long)view->crc,
            (unsigned long)view->dropped,
            (unsigned long)view->uart_errors);
        canvas_draw_str(canvas, 2, 40, line);
        snprintf(
            line,
            sizeof(line),
            "TO %lu  Reconnect %lu",
            (unsigned long)view->timeouts,
            (unsigned long)view->reconnects);
        canvas_draw_str(canvas, 2, 50, line);
        if(view->have_ping) {
            snprintf(line, sizeof(line), "OK: Ping  %lu ms", (unsigned long)view->ping_ms);
            controls = line;
        } else if(view->linked) {
            controls = "OK: Ping  < >: Page";
        }
        break;
    case HardwareModule:
        if(!view->module_valid) {
            canvas_draw_str(canvas, 2, 32, "Module stats unavailable");
        } else {
            snprintf(
                line,
                sizeof(line),
                "RX %luB  TX %luB",
                (unsigned long)view->module_rx,
                (unsigned long)view->module_tx);
            canvas_draw_str(canvas, 2, 20, line);
            snprintf(
                line,
                sizeof(line),
                "Frames %lu  CRC %lu",
                (unsigned long)view->module_frames,
                (unsigned long)view->module_crc);
            canvas_draw_str(canvas, 2, 30, line);
            snprintf(
                line,
                sizeof(line),
                "Sessions %lu  Expired %lu",
                (unsigned long)view->sessions,
                (unsigned long)view->expired);
            canvas_draw_str(canvas, 2, 40, line);
            snprintf(
                line,
                sizeof(line),
                "Min KB %lu / PSRAM %lu",
                (unsigned long)(view->min_heap >> 10),
                (unsigned long)(view->free_psram >> 10));
            canvas_draw_str(canvas, 2, 50, line);
        }
        break;
    case HardwareTest:
        if(view->test_waiting) {
            canvas_draw_str(canvas, 2, 32, "Running module checks");
        } else if(view->linked && view->capable) {
            snprintf(line, sizeof(line), "CRC vector: %s", result(view->tests, view->passed, 1));
            canvas_draw_str(canvas, 2, 23, line);
            snprintf(
                line, sizeof(line), "WBLP roundtrip: %s", result(view->tests, view->passed, 2));
            canvas_draw_str(canvas, 2, 35, line);
            snprintf(line, sizeof(line), "RAM pattern: %s", result(view->tests, view->passed, 4));
            canvas_draw_str(canvas, 2, 47, line);
            controls = "OK: Run  < >: Page";
        } else {
            canvas_draw_str(canvas, 2, 32, "Self-test unavailable");
        }
        break;
    case HardwareLed:
        if(!view->linked || !view->led_capable) {
            canvas_draw_str(canvas, 2, 32, "Identify unavailable");
        } else {
            const char* status = view->led_waiting   ? "Sending request..." :
                                 view->led_requested ? "Identify requested" :
                                                       "Blue light for 2 seconds";
            canvas_draw_str(canvas, 2, 32, status);
            if(view->led_requested) canvas_draw_str(canvas, 2, 45, "Check the LED on ESP32");
            controls = "OK: Identify  < >: Page";
        }
        break;
    case HardwarePower:
        if(view->power_usb) {
            canvas_draw_str(canvas, 2, 23, "Pin 1: 5V from USB");
            canvas_draw_str(canvas, 2, 36, "Unplug USB to turn off");
            controls = "< >: Page    Back: Exit";
        } else if(view->power_confirmation == HardwarePowerOn) {
            canvas_draw_str(canvas, 2, 25, "Unplug ESP32 USB power.");
            canvas_draw_str(canvas, 2, 39, "Use a verified 5V adapter.");
            controls = "OK: Turn on  Back: Cancel";
        } else if(view->power_confirmation == HardwarePowerOff) {
            canvas_draw_str(canvas, 2, 25, "Turn off power on pin 1?");
            canvas_draw_str(canvas, 2, 39, "ESP32 may disconnect.");
            controls = "OK: Turn off  Back: Cancel";
        } else {
            canvas_draw_str(canvas, 2, 23, view->power_enabled ? "Pin 1: 5V on" : "Pin 1: 5V off");
            if(view->power_requested && !view->power_enabled)
                canvas_draw_str(canvas, 2, 36, "Output requested");
            else if(view->power_enabled && view->power_owned)
                canvas_draw_str(canvas, 2, 36, "Turns off when app exits");
            controls = (view->power_enabled || view->power_requested) ? "OK: Turn off  < >: Page" :
                                                                        "OK: Turn on  < >: Page";
        }
        break;
    default:
        break;
    }
    canvas_draw_str(canvas, 2, 63, controls);
}
