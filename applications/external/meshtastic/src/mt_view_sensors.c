// SPDX-License-Identifier: GPL-3.0-only
#include "mt_view_sensors.h"
#include "mt_prof.h"
#include "mt_view_text.h"

#include <furi.h>
#include <gui/elements.h>

#define MT_SENSORS_WIDTH 123 // the scrollbar has the rest

struct MtViewSensors {
    View* view;
    volatile bool shown; // between its enter and its exit: updates are for nothing else
    MtViewSensorsBridgeCallback bridge_cb;
    void* bridge_ctx;
    MtViewPageCallback page_cb;
    void* page_ctx;
};

typedef struct {
    MtWxReading reading;
    uint32_t heard_tick;
} MtSensor;

typedef struct {
    bool listening;
    uint32_t bridged;
    uint8_t count;
    uint8_t cursor;
    uint8_t top;
    MtSensor sensors[MT_SENSORS_MAX]; // in the order they were first heard
} MtViewSensorsModel;

uint32_t mt_view_sensors_key(const MtWxReading* reading) {
    return ((uint32_t)reading->protocol << 16) | ((uint32_t)reading->id << 8) | reading->channel;
}

static void mt_view_sensors_draw_body(Canvas* canvas, void* _model);
static void mt_view_sensors_draw(Canvas* canvas, void* _model) {
    uint32_t t0 = mt_prof_start();
    mt_view_sensors_draw_body(canvas, _model);
    mt_prof_end(MtProfDrawSensors, t0);
}

static void mt_view_sensors_draw_body(Canvas* canvas, void* _model) {
    MtViewSensorsModel* vm = _model;
    static const char* const kinds[MT_WX_PROTOCOLS] = {"Nexus", "Acurite", "GT-02"};
    char text[40];
    char age[16];

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    mt_view_header_draw(canvas, "Sensors", vm->listening ? "433.92 MHz" : "off");

    if(!vm->listening) {
        canvas_draw_str(canvas, 0, 25, "Weather sensors on 433 MHz");
        canvas_draw_str(canvas, 0, 35, "are not listened for.");
        canvas_draw_str(canvas, 0, 49, "Settings: 433 sensors.");
        return;
    }
    if(!vm->count) {
        canvas_draw_str(canvas, 0, 25, "Listening for weather");
        canvas_draw_str(canvas, 0, 35, "sensors. They speak up");
        canvas_draw_str(canvas, 0, 45, "about once a minute.");
        return;
    }
    if(vm->cursor >= vm->count) vm->cursor = vm->count - 1;
    if(vm->cursor < vm->top) vm->top = vm->cursor;
    if(vm->cursor >= vm->top + MT_VIEW_LIST_ROWS) vm->top = vm->cursor - MT_VIEW_LIST_ROWS + 1;

    uint32_t now = furi_get_tick();
    for(uint8_t row = 0; row < MT_VIEW_LIST_ROWS && vm->top + row < vm->count; row++) {
        const MtSensor* s = &vm->sensors[vm->top + row];
        const MtWxReading* r = &s->reading;
        int32_t y = MT_VIEW_LIST_TOP + row * MT_VIEW_TEXT_EMOJI_ROW_H;
        int32_t base = y + MT_VIEW_TEXT_EMOJI_BASE;
        if(vm->top + row == vm->cursor) {
            canvas_draw_box(canvas, 0, y, MT_SENSORS_WIDTH, MT_VIEW_TEXT_EMOJI_ROW_H);
            canvas_set_color(canvas, ColorWhite);
        }
        // "*" marks the one that goes out on the mesh.
        int16_t t = r->temperature_c10;
        size_t n = snprintf(
            text,
            sizeof(text),
            "%s%s",
            mt_view_sensors_key(r) == vm->bridged ? "*" : "",
            kinds[r->protocol < MT_WX_PROTOCOLS ? r->protocol : 0]);
        if(r->channel != MT_WX_NO_CHANNEL)
            n += snprintf(text + n, sizeof(text) - n, " %u", r->channel);
        n += snprintf(
            text + n,
            sizeof(text) - n,
            "  %s%d.%dC",
            t < 0 ? "-" : "",
            (t < 0 ? -t : t) / 10,
            (t < 0 ? -t : t) % 10);
        if(r->humidity != MT_WX_NO_HUMIDITY) {
            n += snprintf(text + n, sizeof(text) - n, " %u%%", r->humidity);
        }
        if(r->battery_low) snprintf(text + n, sizeof(text) - n, " bat");
        canvas_draw_str(canvas, 1, base, text);

        uint32_t seconds = (now - s->heard_tick) / furi_kernel_get_tick_frequency();
        if(seconds < 60) {
            snprintf(age, sizeof(age), "%lus", seconds);
        } else {
            snprintf(age, sizeof(age), "%lum", seconds / 60);
        }
        canvas_draw_str_aligned(canvas, MT_SENSORS_WIDTH - 2, base, AlignRight, AlignBottom, age);
        canvas_set_color(canvas, ColorBlack);
    }
    if(vm->count > MT_VIEW_LIST_ROWS) {
        elements_scrollbar_pos(
            canvas,
            127,
            MT_VIEW_LIST_TOP,
            MT_VIEW_LIST_ROWS * MT_VIEW_TEXT_EMOJI_ROW_H,
            vm->cursor,
            vm->count);
    }
}

static bool mt_view_sensors_input(InputEvent* event, void* context) {
    MtViewSensors* v = context;
    bool step = event->type == InputTypeShort || event->type == InputTypeRepeat;
    if(step && (event->key == InputKeyUp || event->key == InputKeyDown)) {
        with_view_model(
            v->view,
            MtViewSensorsModel * vm,
            {
                if(vm->count) {
                    vm->cursor = event->key == InputKeyUp ?
                                     (uint8_t)((vm->cursor + vm->count - 1) % vm->count) :
                                     (uint8_t)((vm->cursor + 1) % vm->count);
                }
            },
            true);
        return true;
    }
    if(event->type == InputTypeShort && event->key == InputKeyOk) {
        bool changed = false;
        uint32_t bridged = MT_SENSOR_NONE;
        with_view_model(
            v->view,
            MtViewSensorsModel * vm,
            {
                if(vm->listening && vm->cursor < vm->count) {
                    uint32_t key = mt_view_sensors_key(&vm->sensors[vm->cursor].reading);
                    vm->bridged = vm->bridged == key ? MT_SENSOR_NONE : key;
                    bridged = vm->bridged;
                    changed = true;
                }
            },
            true);
        if(changed && v->bridge_cb) v->bridge_cb(v->bridge_ctx, bridged);
        return true;
    }
    if(event->type == InputTypeShort && v->page_cb &&
       (event->key == InputKeyLeft || event->key == InputKeyRight)) {
        v->page_cb(v->page_ctx, event->key == InputKeyLeft ? -1 : 1);
        return true;
    }
    return false;
}

static void mt_view_sensors_enter(void* context) {
    MtViewSensors* v = context;
    v->shown = true;
}

static void mt_view_sensors_exit(void* context) {
    MtViewSensors* v = context;
    v->shown = false;
}

MtViewSensors* mt_view_sensors_alloc(void) {
    MtViewSensors* v = malloc(sizeof(MtViewSensors));
    memset(v, 0, sizeof(MtViewSensors));
    v->view = view_alloc();
    view_allocate_model(v->view, ViewModelTypeLocking, sizeof(MtViewSensorsModel));
    with_view_model(
        v->view,
        MtViewSensorsModel * vm,
        {
            memset(vm, 0, sizeof(MtViewSensorsModel));
            vm->bridged = MT_SENSOR_NONE;
        },
        false);
    view_set_context(v->view, v);
    view_set_enter_callback(v->view, mt_view_sensors_enter);
    view_set_exit_callback(v->view, mt_view_sensors_exit);
    view_set_draw_callback(v->view, mt_view_sensors_draw);
    view_set_input_callback(v->view, mt_view_sensors_input);
    return v;
}

void mt_view_sensors_free(MtViewSensors* v) {
    furi_check(v);
    view_free(v->view);
    free(v);
}

View* mt_view_sensors_get_view(MtViewSensors* v) {
    return v->view;
}

void mt_view_sensors_set_bridge_callback(
    MtViewSensors* v,
    MtViewSensorsBridgeCallback callback,
    void* context) {
    v->bridge_cb = callback;
    v->bridge_ctx = context;
}

void mt_view_sensors_set_page_callback(
    MtViewSensors* v,
    MtViewPageCallback callback,
    void* context) {
    v->page_cb = callback;
    v->page_ctx = context;
}

void mt_view_sensors_set_state(MtViewSensors* v, bool listening, uint32_t bridged_key) {
    with_view_model(
        v->view,
        MtViewSensorsModel * vm,
        {
            vm->listening = listening;
            vm->bridged = bridged_key;
        },
        true);
}

void mt_view_sensors_heard(MtViewSensors* v, const MtWxReading* reading) {
    with_view_model(
        v->view,
        MtViewSensorsModel * vm,
        {
            uint32_t key = mt_view_sensors_key(reading);
            uint8_t slot = vm->count;
            uint8_t oldest = 0;
            for(uint8_t i = 0; i < vm->count; i++) {
                if(mt_view_sensors_key(&vm->sensors[i].reading) == key) slot = i;
                if(vm->sensors[i].heard_tick < vm->sensors[oldest].heard_tick) oldest = i;
            }
            if(slot == vm->count) {
                // A new one: at the end, or in place of the one not heard for longest.
                if(vm->count < MT_SENSORS_MAX) {
                    vm->count++;
                } else {
                    slot = oldest;
                }
            }
            vm->sensors[slot].reading = *reading;
            vm->sensors[slot].heard_tick = furi_get_tick();
        },
        true);
}

void mt_view_sensors_update(MtViewSensors* v) {
    // (A commit of a screen that is not on it still redraws the one that is.)
    if(!v->shown) return;
    with_view_model(v->view, MtViewSensorsModel * vm, { UNUSED(vm); }, true);
}
