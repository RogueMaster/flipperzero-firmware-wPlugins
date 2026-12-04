#pragma once

#include <gui/canvas.h>

/* Draws newline-separated text with an exact line pitch. The stock multiline
 * helper spaces lines too far apart for five to fit under a title. */
void ss_draw_lines(Canvas* canvas, int32_t x, int32_t y, uint8_t line_height, const char* text);
