#pragma once

#include <gui/canvas.h>

#include "../core/keymap_key.h"

typedef struct {
    int32_t ok_x;
    const char* ok_text;

    int32_t x;
    const char* before;
    int32_t arrow_x;
    /* NULL where nothing follows the arrow. */
    const char* after;
} ViewVoiceKeyHint;

void view_voice_key_draw_hint(
    Canvas* canvas,
    int32_t top,
    const ViewVoiceKeyHint* hint,
    KeymapKey key);
