// SPDX-License-Identifier: GPL-3.0-only
#include "mt_view_canned.h"
#include "mt_prof.h"
#include "mt_text.h"
#include "mt_view_header.h"
#include "mt_view_text.h"

#include <gui/elements.h>

#define MT_CANNED_WIDTH 123 // the scrollbar has the rest

struct MtViewCanned {
    View* view;
    volatile bool shown; // between its enter and its exit: updates are for nothing else
    MtViewCannedSendCallback send_cb;
    void* send_ctx;
    MtViewCannedTypeCallback type_cb;
    void* type_ctx;
    MtViewCannedTypeCallback morse_cb;
    void* morse_ctx;
    uint32_t back_view; // GUI thread only
};

typedef struct {
    MtModel* model;
    uint32_t to;
    uint8_t channel;
    uint16_t cursor; // row 0 is "Type a message...", row i the canned message i - 1
    uint16_t top;
} MtViewCannedModel;

#define MT_CANNED_TYPE_ROW  "Type a message..."
#define MT_CANNED_MORSE_ROW "Key in Morse..."
// The rows above the canned messages: the keyboard's, and the keyer's when it is on.
#define MT_CANNED_ACTIONS   (v_morse ? 2 : 1)

static bool v_morse; // the keyer's row is shown (Settings: Morse keyer); GUI thread

// Call with the model lock held. The rows: the actions, then the canned messages.
static uint16_t mt_view_canned_rows(MtModel* m) {
    return MT_CANNED_ACTIONS + mt_text_list_count(m->canned, '|');
}

static void mt_view_canned_draw_body(Canvas* canvas, void* _model);
static void mt_view_canned_draw(Canvas* canvas, void* _model) {
    uint32_t t0 = mt_prof_start();
    mt_view_canned_draw_body(canvas, _model);
    mt_prof_end(MtProfDrawCanned, t0);
}

static void mt_view_canned_draw_body(Canvas* canvas, void* _model) {
    MtViewCannedModel* vm = _model;
    MtModel* m = vm->model;
    char text[MT_MESSAGE_LEN];

    canvas_clear(canvas);

    mt_model_lock(m);
    // Who it goes to: "To #LongFast", or "To Base Camp" for one node.
    if(vm->to == MT_BROADCAST) {
        char channel[MT_CHANNEL_NAME_LEN + 4];
        mt_model_channel_name(m, vm->channel, channel, sizeof(channel));
        snprintf(text, sizeof(text), "To #%s", channel);
    } else {
        const MtNode* node = mt_model_node_find(m, vm->to);
        if(node) {
            snprintf(text, sizeof(text), "To %s", node->long_name);
        } else {
            snprintf(text, sizeof(text), "To !%08lx", vm->to);
        }
    }
    mt_view_header_draw(canvas, text, NULL);

    uint16_t count = mt_view_canned_rows(m);
    const uint8_t row_h = MT_VIEW_TEXT_EMOJI_ROW_H;
    const uint16_t rows = MT_VIEW_LIST_ROWS;
    if(vm->cursor >= count) vm->cursor = count - 1;
    if(vm->cursor < vm->top) vm->top = vm->cursor;
    if(vm->cursor >= vm->top + rows) vm->top = vm->cursor - rows + 1;

    for(uint16_t row = 0; row < rows && vm->top + row < count; row++) {
        int32_t y = MT_VIEW_LIST_TOP + row * row_h;
        if(vm->top + row == 0) {
            strlcpy(text, MT_CANNED_TYPE_ROW, sizeof(text));
        } else if(v_morse && vm->top + row == 1) {
            strlcpy(text, MT_CANNED_MORSE_ROW, sizeof(text));
        } else {
            mt_text_list_item(
                m->canned, '|', vm->top + row - MT_CANNED_ACTIONS, text, sizeof(text));
        }
        if(vm->top + row == vm->cursor) {
            canvas_draw_box(canvas, 0, y, MT_CANNED_WIDTH, row_h);
            canvas_set_color(canvas, ColorWhite);
        }
        mt_view_text_draw(
            canvas, 2, y, row_h, text, mt_view_text_fit(canvas, text, MT_CANNED_WIDTH - 4));
        canvas_set_color(canvas, ColorBlack);
    }
    mt_model_unlock(m);

    if(count > rows) {
        elements_scrollbar_pos(canvas, 127, MT_VIEW_LIST_TOP, rows * row_h, vm->cursor, count);
    }
}

static bool mt_view_canned_input(InputEvent* event, void* context) {
    MtViewCanned* v = context;
    bool step = event->type == InputTypeShort || event->type == InputTypeRepeat;

    if(step && (event->key == InputKeyUp || event->key == InputKeyDown)) {
        with_view_model(
            v->view,
            MtViewCannedModel * vm,
            {
                mt_model_lock(vm->model);
                uint16_t count = mt_view_canned_rows(vm->model);
                mt_model_unlock(vm->model);
                vm->cursor = event->key == InputKeyUp ? (vm->cursor + count - 1) % count :
                                                        (vm->cursor + 1) % count;
            },
            true);
        return true;
    }

    if(event->type == InputTypeShort && event->key == InputKeyOk) {
        // The text is copied out under the locks; the callback runs without them.
        char* text = malloc(MT_MESSAGE_LEN);
        uint32_t to = 0;
        uint8_t channel = 0;
        bool picked = false;
        bool type = false;
        bool morse = false;
        with_view_model(
            v->view,
            MtViewCannedModel * vm,
            {
                type = vm->cursor == 0;
                morse = v_morse && vm->cursor == 1;
                if(!type && !morse) {
                    mt_model_lock(vm->model);
                    picked = mt_text_list_item(
                        vm->model->canned,
                        '|',
                        vm->cursor - MT_CANNED_ACTIONS,
                        text,
                        MT_MESSAGE_LEN);
                    mt_model_unlock(vm->model);
                }
                to = vm->to;
                channel = vm->channel;
            },
            false);
        if(type && v->type_cb) v->type_cb(v->type_ctx, to, channel);
        if(morse && v->morse_cb) v->morse_cb(v->morse_ctx, to, channel);
        if(picked && v->send_cb) v->send_cb(v->send_ctx, to, channel, text);
        free(text);
        return true;
    }
    return false;
}

static void mt_view_canned_enter(void* context) {
    MtViewCanned* v = context;
    v->shown = true;
}

static void mt_view_canned_exit(void* context) {
    MtViewCanned* v = context;
    v->shown = false;
}

MtViewCanned* mt_view_canned_alloc(MtModel* model) {
    MtViewCanned* v = malloc(sizeof(MtViewCanned));
    memset(v, 0, sizeof(MtViewCanned));
    v->view = view_alloc();
    view_allocate_model(v->view, ViewModelTypeLocking, sizeof(MtViewCannedModel));
    with_view_model(
        v->view,
        MtViewCannedModel * vm,
        {
            memset(vm, 0, sizeof(MtViewCannedModel));
            vm->model = model;
            vm->to = MT_BROADCAST;
        },
        false);
    view_set_context(v->view, v);
    view_set_enter_callback(v->view, mt_view_canned_enter);
    view_set_exit_callback(v->view, mt_view_canned_exit);
    view_set_draw_callback(v->view, mt_view_canned_draw);
    view_set_input_callback(v->view, mt_view_canned_input);
    return v;
}

void mt_view_canned_free(MtViewCanned* v) {
    furi_check(v);
    view_free(v->view);
    free(v);
}

View* mt_view_canned_get_view(MtViewCanned* v) {
    return v->view;
}

void mt_view_canned_set_send_callback(
    MtViewCanned* v,
    MtViewCannedSendCallback callback,
    void* context) {
    v->send_cb = callback;
    v->send_ctx = context;
}

void mt_view_canned_set_morse_enabled(MtViewCanned* v, bool enabled) {
    UNUSED(v);
    v_morse = enabled;
}

void mt_view_canned_set_morse_callback(
    MtViewCanned* v,
    MtViewCannedTypeCallback callback,
    void* context) {
    v->morse_cb = callback;
    v->morse_ctx = context;
}

void mt_view_canned_set_type_callback(
    MtViewCanned* v,
    MtViewCannedTypeCallback callback,
    void* context) {
    v->type_cb = callback;
    v->type_ctx = context;
}

void mt_view_canned_set_target(MtViewCanned* v, uint32_t to, uint8_t channel, uint32_t back_view) {
    v->back_view = back_view;
    with_view_model(
        v->view,
        MtViewCannedModel * vm,
        {
            vm->to = to;
            vm->channel = channel;
            // The first canned message; the keyboard and the keyer are just above.
            vm->cursor = MT_CANNED_ACTIONS;
            vm->top = 0;
        },
        true);
}

uint32_t mt_view_canned_get_back_view(MtViewCanned* v) {
    return v->back_view;
}

void mt_view_canned_update(MtViewCanned* v) {
    // (A commit of a screen that is not on it still redraws the one that is.)
    if(!v->shown) return;
    with_view_model(v->view, MtViewCannedModel * vm, { UNUSED(vm); }, true);
}
