#pragma once

#include <gui/icon.h>
#include "../lrf_model.h"

#define LRF_MENU_ITEM_COUNT 7U

typedef struct {
    const char* label;
    const Icon* icon;
    LrfPage page;
} LrfMenuItem;

/* Shared by drawing and navigation, so labels and destinations cannot drift. */
const LrfMenuItem* lrf_menu_item(uint8_t slot, uint8_t count);
bool lrf_page_uses_laser(LrfPage page);
bool lrf_page_uses_accel(LrfPage page);
