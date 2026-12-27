// SPDX-License-Identifier: GPL-3.0-only
#include "mt_view_alarm.h"
#include "mt_icons.h"
#include "mt_prof.h"
#include "mt_text.h"
#include "mt_view_text.h"

#include <gui/elements.h>

struct MtViewAlarm {
    View* view;
    volatile bool shown; // between its enter and its exit: updates are for nothing else
    MtViewAlarmAckCallback ack_cb;
    void* ack_ctx;
};

typedef struct {
    MtModel* model;
    uint32_t seq;
    uint16_t count;
} MtViewAlarmModel;

static void mt_view_alarm_draw_body(Canvas* canvas, void* _model);
static void mt_view_alarm_draw(Canvas* canvas, void* _model) {
    uint32_t t0 = mt_prof_start();
    mt_view_alarm_draw_body(canvas, _model);
    mt_prof_end(MtProfDrawAlarm, t0);
}

static void mt_view_alarm_draw_body(Canvas* canvas, void* _model) {
    MtViewAlarmModel* vm = _model;
    MtModel* m = vm->model;
    char line[MT_MESSAGE_LEN];
    char age[8];

    // Black and white by turns, twice a second or so.
    bool inverted = (furi_get_tick() / furi_ms_to_ticks(400)) & 1;
    canvas_clear(canvas);
    if(inverted) {
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_box(canvas, 0, 0, 128, 64);
        canvas_set_color(canvas, ColorWhite);
    } else {
        canvas_set_color(canvas, ColorBlack);
    }

    canvas_set_font(canvas, FontPrimary);
    if(vm->count > 1) {
        snprintf(line, sizeof(line), "ALARM  x%u", vm->count);
    } else {
        snprintf(line, sizeof(line), "ALARM");
    }
    canvas_draw_str_aligned(canvas, 64, 11, AlignCenter, AlignBottom, line);

    mt_model_lock(m);
    int32_t index = mt_model_message_index(m, vm->seq);
    const MtMessage* msg = index >= 0 ? mt_model_message_at(m, (uint16_t)index) : NULL;
    if(msg) {
        const MtNode* from = mt_model_node_find(m, msg->from);
        mt_text_age(age, sizeof(age), mt_model_now(m), msg->rx_time);
        if(from) {
            snprintf(line, sizeof(line), "%s", from->long_name);
        } else {
            snprintf(line, sizeof(line), "!%08lx", msg->from);
        }
        for(size_t len = strlen(line); len && canvas_string_width(canvas, line) > 126;) {
            line[--len] = '\0';
        }
        canvas_draw_str_aligned(canvas, 64, 24, AlignCenter, AlignBottom, line);
        canvas_set_font(canvas, FontSecondary);
        // What it said, on two lines at most.
        size_t fit = mt_view_text_fit(canvas, msg->text, 126);
        mt_view_text_draw(canvas, 1, 27, MT_VIEW_TEXT_ROW_H, msg->text, fit);
        const char* rest = msg->text + fit;
        while(*rest == ' ')
            rest++;
        mt_view_text_draw(
            canvas, 1, 37, MT_VIEW_TEXT_ROW_H, rest, mt_view_text_fit(canvas, rest, 126));
        snprintf(line, sizeof(line), "%s ago", age);
        canvas_draw_str(canvas, 1, 62, strcmp(age, "now") == 0 ? "just now" : line);
    }
    mt_model_unlock(m);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 127, 62, AlignRight, AlignBottom, "OK: quiet");
    // The logo, its black only: what is under it shows through.
    if(mt_icon_logo) {
        canvas_set_bitmap_mode(canvas, true);
        canvas_draw_icon(canvas, 1, 1, mt_icon_logo);
        canvas_set_bitmap_mode(canvas, false);
    }

    canvas_set_color(canvas, ColorBlack);
}

static bool mt_view_alarm_input(InputEvent* event, void* context) {
    MtViewAlarm* v = context;
    // Any press of OK or Back is the acknowledgement; nothing else leaves this screen.
    if(event->type == InputTypeShort && (event->key == InputKeyOk || event->key == InputKeyBack)) {
        if(v->ack_cb) v->ack_cb(v->ack_ctx);
    }
    return true;
}

static void mt_view_alarm_enter(void* context) {
    MtViewAlarm* v = context;
    v->shown = true;
}

static void mt_view_alarm_exit(void* context) {
    MtViewAlarm* v = context;
    v->shown = false;
}

MtViewAlarm* mt_view_alarm_alloc(MtModel* model) {
    MtViewAlarm* v = malloc(sizeof(MtViewAlarm));
    memset(v, 0, sizeof(MtViewAlarm));
    v->view = view_alloc();
    view_allocate_model(v->view, ViewModelTypeLocking, sizeof(MtViewAlarmModel));
    with_view_model(
        v->view,
        MtViewAlarmModel * vm,
        {
            vm->model = model;
            vm->seq = 0;
            vm->count = 0;
        },
        false);
    view_set_context(v->view, v);
    view_set_enter_callback(v->view, mt_view_alarm_enter);
    view_set_exit_callback(v->view, mt_view_alarm_exit);
    view_set_draw_callback(v->view, mt_view_alarm_draw);
    view_set_input_callback(v->view, mt_view_alarm_input);
    return v;
}

void mt_view_alarm_free(MtViewAlarm* v) {
    furi_check(v);
    view_free(v->view);
    free(v);
}

View* mt_view_alarm_get_view(MtViewAlarm* v) {
    return v->view;
}

void mt_view_alarm_set_ack_callback(MtViewAlarm* v, MtViewAlarmAckCallback callback, void* context) {
    v->ack_cb = callback;
    v->ack_ctx = context;
}

void mt_view_alarm_set(MtViewAlarm* v, uint32_t message_seq, uint16_t count) {
    with_view_model(
        v->view,
        MtViewAlarmModel * vm,
        {
            vm->seq = message_seq;
            vm->count = count;
        },
        true);
}

void mt_view_alarm_update(MtViewAlarm* v) {
    // (A commit of a screen that is not on it still redraws the one that is.)
    if(!v->shown) return;
    with_view_model(v->view, MtViewAlarmModel * vm, { UNUSED(vm); }, true);
}
