#pragma once

#include <furi.h>
#include <gui/canvas.h>

#include "../core/layout.h"

typedef struct {
    const Icon* mark;
    /* Allocated and freed by the caller of view_label_cut. */
    FuriString* text;
    size_t width;
} ViewLabel;

size_t view_label_width(Canvas* canvas, const LayoutLabel* label, size_t most);

void view_label_cut(Canvas* canvas, const LayoutLabel* label, size_t room, ViewLabel* cut);

void view_label_draw(Canvas* canvas, int32_t x, int32_t top, const ViewLabel* cut, Color color);
