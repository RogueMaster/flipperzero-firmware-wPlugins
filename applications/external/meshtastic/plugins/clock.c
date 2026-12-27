// SPDX-License-Identifier: GPL-3.0-only
// Desk clock, a plugin: the time large, the unread count and the last message, for a
// Flipper docked on USB power. It comes up when USB power does (and from the home menu),
// and goes when it does, or with Back or OK.
#include "../src/mt_icons.h"
#include "../src/mt_plugin.h"

#define MT_CLOCK_TIME_X 19 // the logo before it
#include "../src/mt_text.h"

#include <datetime/datetime.h>
#include <furi_hal_rtc.h>

typedef struct {
    const MtPluginHost* host;
    View* view;
} MtClock;

typedef struct {
    MtModel* model;
} MtClockModel;

static void mt_clock_draw(Canvas* canvas, void* _model) {
    MtClockModel* vm = _model;
    MtModel* m = vm->model;
    char line[MT_MESSAGE_LEN + 32];
    DateTime t;
    furi_hal_rtc_get_datetime(&t);

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontBigNumbers);
    snprintf(line, sizeof(line), "%02u:%02u", t.hour, t.minute);
    canvas_draw_str_aligned(canvas, MT_CLOCK_TIME_X, 16, AlignLeft, AlignBottom, line);
    // The logo, its black only: what is under it shows through.
    if(mt_icon_logo) {
        canvas_set_bitmap_mode(canvas, true);
        canvas_draw_icon(canvas, 0, 3, mt_icon_logo);
        canvas_set_bitmap_mode(canvas, false);
    }

    static const char* const days[] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
    canvas_set_font(canvas, FontSecondary);
    snprintf(line, sizeof(line), "%s %u/%u", days[(t.weekday + 6) % 7], t.month, t.day);
    canvas_draw_str_aligned(canvas, 127, 7, AlignRight, AlignBottom, line);

    mt_model_lock(m);
    uint16_t unread = mt_model_unread(m);
    const MtMessage* last = NULL;
    for(uint16_t i = 0; i < m->message_count && !last; i++) {
        const MtMessage* msg = mt_model_message_at(m, i);
        if(msg->status == MtMessageReceived) last = msg;
    }
    snprintf(line, sizeof(line), "%u new", unread);
    canvas_set_font(canvas, unread ? FontPrimary : FontSecondary);
    canvas_draw_str_aligned(canvas, 127, 17, AlignRight, AlignBottom, line);
    canvas_draw_line(canvas, 0, 20, 127, 20);

    if(last) {
        // Who, then what they said, large, on as many lines as fit.
        const MtNode* from = mt_model_node_find(m, last->from);
        char age[8];
        mt_text_age(age, sizeof(age), mt_model_now(m), last->rx_time);
        snprintf(line, sizeof(line), "%s  %s", from ? from->long_name : "?", age);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 0, 29, line);
        canvas_set_font(canvas, FontPrimary);
        // Emoji pairs are left out here: the big font has no pictures.
        char text[MT_MESSAGE_LEN];
        size_t n = 0;
        for(const char* s = last->text; *s && n < sizeof(text) - 1; s++) {
            if(!((uint8_t)*s & 0x80)) text[n++] = *s;
        }
        text[n] = '\0';
        const char* p = text;
        for(int32_t y = 41; y <= 63 && *p; y += 11) {
            while(*p == ' ')
                p++;
            size_t fit = 0, space = 0;
            char row[40];
            while(p[fit] && fit < sizeof(row) - 1) {
                row[fit] = p[fit];
                row[fit + 1] = '\0';
                if(canvas_string_width(canvas, row) > 127) break;
                if(p[fit] == ' ') space = fit;
                fit++;
            }
            if(p[fit] && space) fit = space;
            memcpy(row, p, fit);
            row[fit] = '\0';
            canvas_draw_str(canvas, 0, y, row);
            p += fit ? fit : 1;
        }
    } else {
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 0, 34, "No messages yet.");
    }
    mt_model_unlock(m);
}

static bool mt_clock_input(InputEvent* event, void* context) {
    MtClock* c = context;
    if(event->type == InputTypeShort && event->key == InputKeyOk) {
        c->host->close(c->host->app);
        return true;
    }
    return false;
}

static void* mt_clock_alloc(const MtPluginHost* host) {
    mt_icon_logo = host->logo;
    mt_icon_chirpy = host->chirpy;
    for(int part = 0; part < MtChirpyPartCount; part++) {
        mt_icon_chirpy_parts[part] = host->chirpy_parts[part];
    }
    MtClock* c = malloc(sizeof(MtClock));
    c->host = host;
    c->view = view_alloc();
    view_allocate_model(c->view, ViewModelTypeLocking, sizeof(MtClockModel));
    with_view_model(c->view, MtClockModel * vm, { vm->model = host->model; }, false);
    view_set_context(c->view, c);
    view_set_draw_callback(c->view, mt_clock_draw);
    view_set_input_callback(c->view, mt_clock_input);
    return c;
}

static View* mt_clock_view(void* context) {
    return ((MtClock*)context)->view;
}

static void mt_clock_free(void* context) {
    MtClock* c = context;
    view_free(c->view);
    free(c);
}

static void mt_clock_tick(void* context) {
    MtClock* c = context;
    with_view_model(c->view, MtClockModel * vm, { UNUSED(vm); }, true);
}

static const MtPluginApi mt_clock_api = {
    .alloc = mt_clock_alloc,
    .get_view = mt_clock_view,
    .free = mt_clock_free,
    .tick = mt_clock_tick,
};

MT_PLUGIN_DEFINE(mt_plugin_clock_ep, mt_clock_api)
