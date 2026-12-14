#pragma once

#include <gui/canvas.h>
#include "../../protocol/shared/wblp.h"
#include "../../protocol/shared/wblp_ble.h"

typedef struct {
    bool visible, confirm, have_record, truncated;
    uint8_t state, index, count;
    uint8_t record[WBLP_BLE_GATT_RECORD_SIZE];
    bool characteristic, char_loaded, char_truncated;
    uint8_t char_state, char_index, char_count;
    uint8_t char_record[WBLP_BLE_CHAR_RECORD_SIZE];
    bool read_visible, read_confirm;
    uint8_t read_state, read_length;
    uint8_t read_value[WBLP_BLE_READ_MAX];
} GattView;

void gatt_view_draw(
    Canvas* canvas,
    const GattView* view,
    const uint8_t* address,
    uint8_t extra_caps);
void gatt_view_clear_read(GattView* view);
bool gatt_view_reply(GattView* view, uint8_t request, const WblpFrame* frame);
