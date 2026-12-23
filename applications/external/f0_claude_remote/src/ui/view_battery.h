#pragma once

#include <gui/canvas.h>
#include <stdbool.h>
#include <stdint.h>

void view_battery_draw(Canvas* canvas, uint8_t charge, bool charging);
