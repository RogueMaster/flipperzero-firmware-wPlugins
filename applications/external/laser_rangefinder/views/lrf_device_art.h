#pragma once
#include <gui/canvas.h>
#include <stdbool.h>
void lrf_draw_device(Canvas* canvas, int x, int y, bool flat);
void lrf_draw_device_about(Canvas* canvas, int x, int y);
/* Height first step: device plus a mini pitch indicator inside its screen. */
void lrf_draw_device_height(Canvas* canvas, int x, int y, bool flat, float pitch_deg);
