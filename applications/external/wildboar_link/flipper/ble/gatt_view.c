#include "gatt_view.h"
#include "../../protocol/shared/wblp_wifi.h"
#include "../../protocol/shared/wblp_network.h"
#include <stdio.h>

static void draw_uuid(Canvas* canvas, const uint8_t* uuid, uint8_t size, uint8_t y) {
    char line[17];
    for(uint8_t offset = 0; offset < size; offset += 8) {
        const uint8_t remaining = size - offset;
        const uint8_t width = remaining < 8 ? remaining : 8;
        for(uint8_t i = 0; i < width; ++i)
            snprintf(line + 2 * i, 3, "%02X", uuid[size - 1 - offset - i]);
        canvas_draw_str(canvas, 2, y + offset * 11 / 8, line);
    }
}

static void draw_characteristic(Canvas* canvas, const GattView* view, bool can_read) {
    canvas_draw_str(canvas, 2, 62, can_read ? "OK: Read  Up/Down  Back" : "Up/Down   Back");
    if(view->char_state == WBLP_WIFI_FAILED) {
        canvas_draw_str(canvas, 2, 33, "Metadata unavailable");
    } else if(view->char_state == WBLP_WIFI_READY && !view->char_count) {
        canvas_draw_str(canvas, 2, 33, "No characteristics");
    } else if(!view->char_loaded) {
        canvas_draw_str(canvas, 2, 33, "Loading...");
    } else {
        char line[27];
        const uint8_t* record = view->char_record;
        const uint8_t props = record[WBLP_BLE_CHAR_PROPERTIES];
        snprintf(
            line,
            sizeof(line),
            "%u/%u%s   Props %02X",
            view->char_index + 1u,
            (unsigned)view->char_count,
            view->char_truncated ? "+" : "",
            props);
        canvas_draw_str(canvas, 2, 21, line);
        draw_uuid(canvas, record + WBLP_BLE_CHAR_UUID, record[2], 32);
        snprintf(
            line,
            sizeof(line),
            "%s%s%s%s%s",
            props & WBLP_BLE_CHAR_READ ? "R " : "",
            props & WBLP_BLE_CHAR_WRITE ? "W " : "",
            props & WBLP_BLE_CHAR_WRITE_NR ? "WNR " : "",
            props & WBLP_BLE_CHAR_NOTIFY ? "Notify " : "",
            props & WBLP_BLE_CHAR_INDICATE ? "Indicate" : "");
        canvas_draw_str(canvas, 2, 53, line);
    }
}

static void draw_read(Canvas* canvas, const GattView* view) {
    const char* controls = "Back";
    if(view->read_confirm) {
        canvas_draw_str(canvas, 2, 30, "Read selected value?");
        controls = "OK: Read   Back";
    } else if(view->read_state == WBLP_WIFI_RUNNING) {
        canvas_draw_str(canvas, 2, 33, "Reading...");
        controls = "Back: Cancel";
    } else if(view->read_state != WBLP_WIFI_READY) {
        canvas_draw_str(canvas, 2, 33, "Read unavailable");
    } else if(!view->read_length) {
        canvas_draw_str(canvas, 2, 33, "Empty value");
    } else {
        char line[17];
        for(uint8_t offset = 0; offset < view->read_length; offset += 8) {
            const uint8_t remaining = view->read_length - offset;
            const uint8_t width = remaining < 8 ? remaining : 8;
            for(uint8_t i = 0; i < width; ++i)
                snprintf(line + 2 * i, 3, "%02X", view->read_value[offset + i]);
            canvas_draw_str(canvas, 2, 23 + offset * 11 / 8, line);
        }
    }
    canvas_draw_str(canvas, 2, 62, controls);
}

void gatt_view_clear_read(GattView* view) {
    view->read_visible = false;
    view->read_confirm = false;
    view->read_state = WBLP_WIFI_IDLE;
    view->read_length = 0;
    wblp_clear_secret(view->read_value, sizeof(view->read_value));
}

void gatt_view_draw(
    Canvas* canvas,
    const GattView* view,
    const uint8_t* address,
    uint8_t extra_caps) {
    char line[27];
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(
        canvas,
        2,
        11,
        view->read_visible   ? "GATT Value" :
        view->characteristic ? "Characteristics" :
                               "GATT Services");
    canvas_set_font(canvas, FontSecondary);
    if(view->read_visible) {
        draw_read(canvas, view);
        return;
    }
    if(view->characteristic) {
        const bool can_read = (extra_caps & WBLP_EXTRA_BLE_READ) && view->char_loaded &&
                              (view->char_record[WBLP_BLE_CHAR_PROPERTIES] & WBLP_BLE_CHAR_READ);
        draw_characteristic(canvas, view, can_read);
        return;
    }
    const char* controls = "Back";
    if(view->confirm) {
        snprintf(
            line,
            sizeof(line),
            "%02X:%02X:%02X:%02X:%02X:%02X",
            address[0],
            address[1],
            address[2],
            address[3],
            address[4],
            address[5]);
        canvas_draw_str(canvas, 2, 25, line);
        canvas_draw_str(canvas, 2, 40, "Your device or authorized?");
        controls = "OK: Discover   Back";
    } else if(view->state == WBLP_WIFI_RUNNING) {
        canvas_draw_str(canvas, 2, 31, "Discovering services...");
        controls = "Back: Cancel";
    } else if(view->state != WBLP_WIFI_READY) {
        canvas_draw_str(canvas, 2, 31, "Discovery failed");
    } else if(!view->count) {
        canvas_draw_str(canvas, 2, 31, "No services reported");
    } else if(!view->have_record) {
        canvas_draw_str(canvas, 2, 31, "Reading service list...");
    } else {
        const uint8_t size = view->record[1];
        snprintf(
            line,
            sizeof(line),
            "%u/%u%s  %s",
            view->index + 1u,
            (unsigned)view->count,
            view->truncated ? "+" : "",
            view->record[WBLP_BLE_GATT_PRIMARY] ? "Primary" : "Secondary");
        canvas_draw_str(canvas, 2, 24, line);
        draw_uuid(canvas, view->record + WBLP_BLE_GATT_UUID, size, 38);
        controls = extra_caps & WBLP_EXTRA_BLE_CHAR ? "OK: Chars   Up/Down" : "Up/Down   Back";
    }
    canvas_draw_str(canvas, 2, 62, controls);
}

static bool characteristic_reply(GattView* view, uint8_t request, const WblpFrame* frame) {
    const uint8_t* p = frame->payload;
    if(request == WBLP_BLE_CHAR_ITEM && frame->type == WBLP_BLE_CHAR_RECORD) {
        if(frame->size != WBLP_BLE_CHAR_RECORD_SIZE || p[0] >= WBLP_BLE_GATT_MAX ||
           p[1] >= WBLP_BLE_CHAR_MAX || (p[2] != 2 && p[2] != 4 && p[2] != 16))
            return false;
        if(view->visible && view->characteristic && p[0] == view->index &&
           p[1] == view->char_index) {
            memcpy(view->char_record, p, sizeof(view->char_record));
            view->char_loaded = true;
        }
        return true;
    }
    if(frame->type != WBLP_BLE_CHAR_STATE || frame->size != WBLP_BLE_CHAR_STATE_SIZE ||
       p[1] > WBLP_WIFI_FAILED || p[2] > WBLP_BLE_CHAR_MAX || p[3] > 1 ||
       (p[1] != WBLP_WIFI_READY && (p[2] || p[3])))
        return false;
    if(view->visible && view->characteristic && p[0] == view->index) {
        view->char_state = p[1] == WBLP_WIFI_IDLE ? WBLP_WIFI_FAILED : p[1];
        view->char_count = p[2];
        view->char_truncated = p[3];
        if(view->char_index >= view->char_count) {
            view->char_index = 0;
            view->char_loaded = false;
        }
    }
    return true;
}

bool gatt_view_reply(GattView* view, uint8_t request, const WblpFrame* frame) {
    if(request >= WBLP_BLE_READ_START && request <= WBLP_BLE_READ_STOP) {
        const uint8_t* p = frame->payload;
        if(frame->type != WBLP_BLE_READ_RESULT || frame->size < WBLP_BLE_READ_HEADER ||
           p[0] > WBLP_WIFI_FAILED || p[1] > WBLP_BLE_READ_MAX ||
           frame->size != WBLP_BLE_READ_HEADER + p[1] || (p[0] != WBLP_WIFI_READY && p[1]))
            return false;
        if(view->read_visible && !view->read_confirm && request != WBLP_BLE_READ_STOP) {
            view->read_state = p[0];
            view->read_length = p[1];
            memcpy(view->read_value, p + WBLP_BLE_READ_HEADER, p[1]);
        }
        return true;
    }
    if(request == WBLP_BLE_CHAR_STATUS || request == WBLP_BLE_CHAR_ITEM)
        return characteristic_reply(view, request, frame);
    const uint8_t* p = frame->payload;
    if(request == WBLP_BLE_GATT_ITEM && frame->type == WBLP_BLE_GATT_RECORD) {
        if(frame->size != WBLP_BLE_GATT_RECORD_SIZE || p[0] >= WBLP_BLE_GATT_MAX ||
           (p[1] != 2 && p[1] != 4 && p[1] != 16) || p[WBLP_BLE_GATT_PRIMARY] > 1)
            return false;
        if(view->visible && p[0] == view->index) {
            memcpy(view->record, p, sizeof(view->record));
            view->have_record = true;
        }
        return true;
    }
    if(frame->type != WBLP_BLE_GATT_STATE || frame->size != WBLP_BLE_GATT_STATE_SIZE ||
       p[0] > WBLP_WIFI_FAILED || p[1] > WBLP_BLE_GATT_MAX || p[2] > 1 ||
       (p[0] != WBLP_WIFI_READY && (p[1] || p[2])))
        return false;
    if(view->visible && request != WBLP_BLE_GATT_STOP) {
        view->state = p[0];
        view->count = p[1];
        view->truncated = p[2];
        if(view->index >= view->count) {
            view->index = 0;
            view->have_record = false;
        }
    }
    return true;
}
