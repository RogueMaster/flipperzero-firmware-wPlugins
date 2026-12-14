#include "mdns_view.h"
#include <stdio.h>

uint8_t mdns_view_input(MdnsView* view, InputKey key) {
    if(key == InputKeyBack) {
        const uint8_t stop = view->state != WBLP_WIFI_IDLE ? WBLP_MDNS_STOP : 0;
        view->visible = false;
        view->state = WBLP_WIFI_IDLE;
        view->have_record = false;
        view->count = view->index = 0;
        return stop;
    }
    if(key == InputKeyOk) {
        if(view->state == WBLP_WIFI_RUNNING) {
            view->state = WBLP_WIFI_IDLE;
            return WBLP_MDNS_STOP;
        }
        view->state = WBLP_WIFI_RUNNING;
        view->have_record = false;
        view->count = view->index = 0;
        return WBLP_MDNS_START;
    }
    if(view->state == WBLP_WIFI_RUNNING) return 0;
    if(key == InputKeyLeft || key == InputKeyRight) {
        const uint8_t stop = view->state != WBLP_WIFI_IDLE ? WBLP_MDNS_STOP : 0;
        view->service = (view->service + (key == InputKeyRight ? 1 : WBLP_MDNS_TYPE_COUNT - 1)) %
                        WBLP_MDNS_TYPE_COUNT;
        view->state = WBLP_WIFI_IDLE;
        view->have_record = false;
        view->count = view->index = 0;
        return stop;
    }
    if(view->state == WBLP_WIFI_READY && key == InputKeyUp && view->index) {
        --view->index;
        view->have_record = false;
    } else if(view->state == WBLP_WIFI_READY && key == InputKeyDown && view->index + 1 < view->count) {
        ++view->index;
        view->have_record = false;
    }
    return 0;
}

void mdns_view_draw(Canvas* canvas, const MdnsView* view) {
    char line[38];
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 10, "Local Services");
    canvas_set_font(canvas, FontSecondary);
    if(view->state == WBLP_WIFI_READY) {
        snprintf(
            line,
            sizeof(line),
            "%s  %u/%u",
            wblp_mdns_type(view->service),
            view->count ? view->index + 1u : 0u,
            (unsigned)view->count);
    } else {
        snprintf(line, sizeof(line), "Type: %s._tcp", wblp_mdns_type(view->service));
    }
    canvas_draw_str(canvas, 2, 21, line);
    if(view->state == WBLP_WIFI_RUNNING) {
        canvas_draw_str(canvas, 2, 36, "Waiting for replies");
        canvas_draw_str(canvas, 2, 62, "OK: Stop   Back");
        return;
    }
    if(view->state == WBLP_WIFI_FAILED)
        canvas_draw_str(canvas, 2, 38, "Discovery unavailable");
    else if(view->state == WBLP_WIFI_READY && !view->count)
        canvas_draw_str(canvas, 2, 38, "No services answered");
    else if(view->have_record) {
        const uint8_t* p = view->record;
        snprintf(line, sizeof(line), "%.21s", p + WBLP_MDNS_INSTANCE);
        canvas_draw_str(canvas, 2, 32, line);
        if(p[WBLP_MDNS_HOST]) {
            snprintf(line, sizeof(line), "%.21s", p + WBLP_MDNS_HOST);
            canvas_draw_str(canvas, 2, 43, line);
        }
        const uint16_t port = wblp_u16(p + 2);
        if(p[4] || p[5] || p[6] || p[7]) {
            snprintf(line, sizeof(line), "%u.%u.%u.%u:%u", p[4], p[5], p[6], p[7], port);
        } else if(port) {
            snprintf(line, sizeof(line), "Port %u   IPv4 --", port);
        } else {
            snprintf(line, sizeof(line), "IPv4 and port unavailable");
        }
        canvas_draw_str(canvas, 2, 54, line);
    } else if(view->count) {
        canvas_draw_str(canvas, 2, 38, "Reading service details");
    } else {
        canvas_draw_str(canvas, 2, 36, "Left/Right: Service type");
    }
    canvas_draw_str(canvas, 2, 63, view->count ? "Up/Down  OK: Query" : "OK: Query   Back");
}
