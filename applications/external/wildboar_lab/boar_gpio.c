#include "boar_gpio.h"

#include <stdio.h>

static bool is_header_adc(const GpioPinRecord* pin) {
    return !pin->debug && pin->number > 0 && pin->channel != FuriHalAdcChannelNone;
}

void boar_gpio_open(BoarGpio* probe) {
    *probe = (BoarGpio){.pin_index = gpio_pins_count};
    boar_gpio_move(probe, true);
}

void boar_gpio_move(BoarGpio* probe, bool forward) {
    if(probe->running || !gpio_pins_count) return;
    size_t index = probe->pin_index < gpio_pins_count ? probe->pin_index : gpio_pins_count - 1;
    const size_t step = forward ? 1 : gpio_pins_count - 1;
    for(size_t i = 0; i < gpio_pins_count; ++i) {
        index = (index + step) % gpio_pins_count;
        if(is_header_adc(&gpio_pins[index])) {
            probe->pin_index = index;
            boar_gpio_disarm(probe);
            return;
        }
    }
}

void boar_gpio_disarm(BoarGpio* probe) {
    probe->running = false;
    probe->armed = false;
    probe->sampled = false;
}

void boar_gpio_toggle(BoarGpio* probe) {
    if(probe->pin_index >= gpio_pins_count) return;
    if(probe->running) {
        boar_gpio_disarm(probe);
    } else if(!probe->armed) {
        probe->armed = true;
    } else {
        probe->running = true;
        probe->sampled = false;
    }
}

uint32_t boar_gpio_wait(const BoarGpio* probe) {
    if(!probe->running) return FuriWaitForever;
    if(!probe->sampled) return 0;
    const uint32_t interval = furi_ms_to_ticks(200);
    const uint32_t elapsed = furi_get_tick() - probe->last_sample;
    return elapsed >= interval ? 0 : interval - elapsed;
}

bool boar_gpio_poll(BoarGpio* probe) {
    if(boar_gpio_wait(probe)) return false;

    const GpioPinRecord* pin = &gpio_pins[probe->pin_index];
    FuriHalAdcHandle* adc = furi_hal_adc_acquire();
    furi_hal_gpio_init(pin->pin, GpioModeAnalog, GpioPullNo, GpioSpeedLow);
    furi_hal_adc_configure(adc);
    const uint16_t raw = furi_hal_adc_read(adc, pin->channel);
    const unsigned millivolts = (unsigned)(furi_hal_adc_convert_to_voltage(adc, raw) + 0.5f);
    furi_hal_adc_release(adc);
    const bool changed = !probe->sampled || millivolts != probe->millivolts ||
                         (raw == 4095) != (probe->raw == 4095);
    probe->raw = raw;
    probe->millivolts = millivolts;
    if(!probe->sampled || probe->millivolts < probe->minimum) probe->minimum = probe->millivolts;
    if(!probe->sampled || probe->millivolts > probe->maximum) probe->maximum = probe->millivolts;
    probe->sampled = true;
    probe->last_sample = furi_get_tick();
    return changed;
}

void boar_gpio_draw(Canvas* canvas, const BoarGpio* probe) {
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 3, 10, "BoarGPIO");
    canvas_draw_line(canvas, 0, 13, 127, 13);
    canvas_set_font(canvas, FontSecondary);
    if(probe->pin_index >= gpio_pins_count) {
        canvas_draw_str(canvas, 3, 33, "No ADC pins available");
        return;
    }

    const GpioPinRecord* pin = &gpio_pins[probe->pin_index];
    char text[30];
    snprintf(text, sizeof(text), "Pin %u / %s", (unsigned)pin->number, pin->name);
    canvas_draw_str(canvas, 3, 22, text);
    if(probe->sampled) {
        canvas_set_font(canvas, FontPrimary);
        if(probe->raw == 4095) {
            canvas_draw_str(canvas, 3, 32, "ADC saturated");
        } else {
            snprintf(text, sizeof(text), "%u mV", probe->millivolts);
            canvas_draw_str(canvas, 3, 32, text);
        }
        canvas_set_font(canvas, FontSecondary);
        snprintf(text, sizeof(text), "Min %u", probe->minimum);
        canvas_draw_str(canvas, 3, 41, text);
        snprintf(text, sizeof(text), "Max %u mV", probe->maximum);
        canvas_draw_str_aligned(canvas, 125, 41, AlignRight, AlignBottom, text);
    } else {
        canvas_draw_str(canvas, 3, 32, probe->armed ? "0-2.048 V DC only" : "Needs connection");
        canvas_draw_str(canvas, 3, 41, probe->armed ? "Signal + common GND" : "See project docs");
    }
    canvas_draw_str(
        canvas,
        3,
        49,
        probe->running ? "OK Stop" :
        probe->armed   ? "OK Confirm connected" :
                         "LR Pin   OK Connect");
}
