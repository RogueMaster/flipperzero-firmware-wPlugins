#include "fap/sfx.h"
#include <furi.h>
#include <furi_hal.h>

void sfx_init(Sfx* sfx) {
    sfx->speaker_mine = furi_hal_speaker_acquire(100);
    sfx->enabled = true;
    sfx->tone_until = 0;
    sfx->vibro_until = 0;
}

void sfx_beep(Sfx* sfx, float freq, uint32_t ms) {
    if(!sfx->speaker_mine || !sfx->enabled) {
        return;
    }
    furi_hal_speaker_start(freq, 0.6f);
    sfx->tone_until = furi_get_tick() + ms;
}

void sfx_vibro(Sfx* sfx, uint32_t ms) {
    furi_hal_vibro_on(true);
    sfx->vibro_until = furi_get_tick() + ms;
}

void sfx_tick(Sfx* sfx) {
    uint32_t t = furi_get_tick();
    if(sfx->tone_until != 0 && t >= sfx->tone_until) {
        furi_hal_speaker_stop();
        sfx->tone_until = 0;
    }
    if(sfx->vibro_until != 0 && t >= sfx->vibro_until) {
        furi_hal_vibro_on(false);
        sfx->vibro_until = 0;
    }
}

void sfx_release(Sfx* sfx) {
    sfx_tick(sfx);
    if(sfx->speaker_mine) {
        furi_hal_speaker_stop();
        furi_hal_speaker_release();
        sfx->speaker_mine = false;
    }
}
