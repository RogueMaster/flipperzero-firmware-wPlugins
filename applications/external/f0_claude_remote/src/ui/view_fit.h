#pragma once

#include <furi.h>
#include <gui/canvas.h>
#include <stddef.h>

void view_fit_str(Canvas* canvas, size_t width, const char* str, FuriString* fit);

void view_fit_draw_str(Canvas* canvas, int32_t x, int32_t y, size_t width, const char* str);
