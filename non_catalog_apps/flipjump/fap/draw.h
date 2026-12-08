#pragma once

#include <gui/gui.h>
#include "fap/snapshot.h"

#define SKIN_COUNT   10
#define SHOP_VISIBLE 5

extern const char* const SKIN_NAMES[SKIN_COUNT];
extern const uint32_t SKIN_PRICES[SKIN_COUNT];

void draw_frame(Canvas* canvas, const Snapshot* snap);
