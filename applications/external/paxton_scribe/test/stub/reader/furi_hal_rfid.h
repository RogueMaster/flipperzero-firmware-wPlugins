#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef void (*Capture)(bool level, uint32_t duration, void* context);
void furi_hal_rfid_tim_read_capture_start(Capture callback, void* context);
static inline void furi_hal_rfid_tim_read_capture_stop(void) {
}
static inline void furi_hal_rfid_tim_read_start(float f, float d) {
    (void)f, (void)d;
}
static inline void furi_hal_rfid_tim_read_stop(void) {
}
static inline void furi_hal_rfid_set_read_pulse(uint32_t p) {
    (void)p;
}
static inline void furi_hal_rfid_set_read_period(uint32_t p) {
    (void)p;
}
static inline void furi_hal_rfid_pins_reset(void) {
}
