#pragma once

#include <furi.h>
#include <gui/canvas.h>
#include <input/input.h>

typedef struct {
    uint16_t channel;
    uint8_t volume;
    uint8_t level;
    uint32_t sampled_at;
    bool connected;
    bool station;
    bool loaded;
    bool dirty;
    bool presets_open;
    uint8_t slot;
    uint8_t presets[4];
    int8_t seek;
    uint16_t seek_start;
    const char* notice;
} BoarFm;

void boar_fm_input(BoarFm* fm, const InputEvent* event);
void boar_fm_stop(BoarFm* fm);
uint32_t boar_fm_wait(const BoarFm* fm);
bool boar_fm_poll(BoarFm* fm);
void boar_fm_draw(Canvas* canvas, const BoarFm* fm);
