#pragma once

#include <gui/canvas.h>

#include "../core/button.h"

typedef struct {
    int32_t ok_x;
    const char* ok_text;

    int32_t x;
    const char* before;
    int32_t arrow_x;
    /* NULL where nothing follows the arrow. */
    const char* after;
} ViewVoiceButtonHint;

void view_voice_button_draw_hint(
    Canvas* canvas,
    int32_t top,
    const ViewVoiceButtonHint* hint,
    Button button);
