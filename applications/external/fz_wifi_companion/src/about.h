#pragma once
#include <gui/canvas.h>
#include <stdint.h>

/* Pure drawing from a snapshot; uses the existing GUI refresh, no timer/task. */
void fw_about_draw(Canvas* canvas, uint8_t frame);
