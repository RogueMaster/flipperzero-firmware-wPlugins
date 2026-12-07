#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool enabled;
    bool speaker_mine;
    uint32_t tone_until;
    uint32_t vibro_until;
} Sfx;

void sfx_init(Sfx* sfx);
void sfx_beep(Sfx* sfx, float freq, uint32_t ms);
void sfx_vibro(Sfx* sfx, uint32_t ms);
void sfx_tick(Sfx* sfx);
void sfx_release(Sfx* sfx);
