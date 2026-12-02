#pragma once

#include <furi_hal.h>
#include <gui/canvas.h>

typedef struct {
    size_t pin_index;
    uint32_t last_sample;
    uint16_t raw;
    unsigned millivolts;
    unsigned minimum;
    unsigned maximum;
    bool armed;
    bool running;
    bool sampled;
} BoarGpio;

void boar_gpio_open(BoarGpio* probe);
void boar_gpio_move(BoarGpio* probe, bool forward);
void boar_gpio_disarm(BoarGpio* probe);
void boar_gpio_toggle(BoarGpio* probe);
uint32_t boar_gpio_wait(const BoarGpio* probe);
bool boar_gpio_poll(BoarGpio* probe);
void boar_gpio_draw(Canvas* canvas, const BoarGpio* probe);
