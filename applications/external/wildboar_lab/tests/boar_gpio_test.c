
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <assert.h>
enum {
    FuriHalAdcChannelNone = -1,
    GpioModeAnalog,
    GpioPullNo,
    GpioSpeedLow
};
typedef int FuriHalAdcHandle;
typedef struct {
    int pin;
    const char* name;
    int channel;
    int number;
    bool debug;
} GpioPinRecord;
static const GpioPinRecord gpio_pins[] = {
    {1, "PA7", 12, 2, false},
    {2, "PB3", FuriHalAdcChannelNone, 5, false},
    {3, "DBG", 1, 6, true},
    {4, "PC3", 4, 7, false},
};
static const size_t gpio_pins_count = sizeof(gpio_pins) / sizeof(gpio_pins[0]);
static uint32_t tick;
static uint16_t sample;
static bool acquired, configured;
static int device, pin_selected;
static uint32_t furi_get_tick(void) {
    return tick;
}
static uint32_t furi_ms_to_ticks(uint32_t time) {
    return time;
}
static FuriHalAdcHandle* furi_hal_adc_acquire(void) {
    assert(!acquired);
    acquired = true;
    return &device;
}
static void furi_hal_gpio_init(int pin, int mode, int pull, int speed) {
    assert(mode == GpioModeAnalog && pull == GpioPullNo && speed == GpioSpeedLow);
    pin_selected = pin;
}
static void furi_hal_adc_configure(FuriHalAdcHandle* adc) {
    assert(adc == &device && acquired);
    configured = true;
}
static uint16_t furi_hal_adc_read(FuriHalAdcHandle* adc, int channel) {
    assert(adc == &device && configured);
    assert((channel == 12 && pin_selected == 1) || (channel == 4 && pin_selected == 4));
    return sample;
}
static float furi_hal_adc_convert_to_voltage(FuriHalAdcHandle* adc, uint16_t raw) {
    assert(adc == &device && configured);
    return raw * 0.5f;
}
static void furi_hal_adc_release(FuriHalAdcHandle* adc) {
    assert(adc == &device && acquired);
    acquired = configured = false;
}
#include "canvas_mock.h"
#include "../boar_gpio.c"

int main(void) {
    BoarGpio probe;
    boar_gpio_open(&probe);
    assert(probe.pin_index == 0 && !boar_gpio_poll(&probe));
    boar_gpio_move(&probe, true);
    assert(probe.pin_index == 3);
    boar_gpio_toggle(&probe);
    assert(probe.armed && !boar_gpio_poll(&probe));
    boar_gpio_toggle(&probe);
    boar_gpio_move(&probe, true);
    assert(probe.pin_index == 3);
    sample = 240;
    assert(boar_gpio_poll(&probe) && probe.minimum == 120 && probe.maximum == 120 && !acquired);
    assert(!boar_gpio_poll(&probe));
    tick += 200;
    sample = 360;
    assert(boar_gpio_poll(&probe) && probe.minimum == 120 && probe.maximum == 180);
    boar_gpio_toggle(&probe);
    assert(!boar_gpio_poll(&probe));
    boar_gpio_toggle(&probe);
    assert(!boar_gpio_poll(&probe));
    boar_gpio_toggle(&probe);
    sample = 4095;
    assert(boar_gpio_poll(&probe) && probe.raw == 4095 && probe.minimum == 2048);
    assert(boar_gpio_wait(&probe) == 200);
    for(size_t i = 0; i < 100; ++i) {
        tick += 200;
        assert(!boar_gpio_poll(&probe) && !acquired && !configured);
    }
    boar_gpio_toggle(&probe);
    assert(boar_gpio_wait(&probe) == FuriWaitForever);
}
