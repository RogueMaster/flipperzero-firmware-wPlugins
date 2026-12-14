#pragma once
#include <gui/canvas.h>
#include <input/input.h>
#include "../../protocol/shared/wblp_mdns.h"

typedef struct {
    bool visible, have_record;
    uint8_t service, state, count, index;
    uint8_t record[WBLP_MDNS_RECORD_SIZE];
} MdnsView;

uint8_t mdns_view_input(MdnsView* view, InputKey key);
void mdns_view_draw(Canvas* canvas, const MdnsView* view);
