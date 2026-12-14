#include "lrf_menu.h"
#include "lrf_icons.h"
#include <stddef.h>

static const LrfMenuItem items[LRF_MENU_ITEM_COUNT] = {
    {"Single", &lrf_icon_single, LrfPageSingle},
    {"Scan", &lrf_icon_scan, LrfPageScan},
    {"Height", &lrf_icon_height, LrfPageHeight},
    {"3D Dist", &lrf_icon_ab, LrfPageAB},
    {"Level", &lrf_icon_level, LrfPageLevel},
    {"About", &lrf_icon_about, LrfPageAbout},
    {"Setup", &lrf_icon_settings, LrfPageSetup},
};

const LrfMenuItem* lrf_menu_item(uint8_t slot, uint8_t count) {
    if(slot >= count) return NULL;
    if(count < LRF_MENU_ITEM_COUNT && slot >= LrfPageAB) ++slot;
    return slot < LRF_MENU_ITEM_COUNT ? &items[slot] : NULL;
}

bool lrf_page_uses_laser(LrfPage page) {
    return page == LrfPageAB || page == LrfPageSingle || page == LrfPageScan ||
           page == LrfPageHeight;
}

bool lrf_page_uses_accel(LrfPage page) {
    return page == LrfPageAB || page == LrfPageHeight || page == LrfPageLevel;
}
