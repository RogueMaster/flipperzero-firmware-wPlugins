// SPDX-License-Identifier: GPL-3.0-only
#include "mt_view_channels.h"
#include "mt_view_text.h"

#include <gui/elements.h>

#define MT_CHANNELS_WIDTH   123 // the scrollbar has the rest
#define MT_CHANNELS_ACTIONS 3 // the rows above the channels

struct MtViewChannels {
    View* view;
    MtViewChannelsActionCallback join_cb;
    void* join_ctx;
    MtViewChannelsActionCallback share_cb;
    void* share_ctx;
    MtViewChannelsActionCallback scan_cb;
    void* scan_ctx;
    MtViewComposeCallback compose_cb;
    void* compose_ctx;
    MtViewPageCallback page_cb;
    void* page_ctx;
};

typedef struct {
    MtModel* model;
    uint16_t cursor;
    uint16_t top;
} MtViewChannelsModel;

// Call with the model lock held. The slots that hold a channel, in order.
static uint8_t mt_view_channels_active(MtModel* m, uint8_t slots[MT_CHANNEL_SLOTS]) {
    uint8_t count = 0;
    for(uint8_t i = 0; i < MT_CHANNEL_SLOTS; i++) {
        if(m->channel_roles[i] != MT_CHANNEL_DISABLED) slots[count++] = i;
    }
    return count;
}

static void mt_view_channels_draw(Canvas* canvas, void* _model) {
    MtViewChannelsModel* vm = _model;
    MtModel* m = vm->model;
    uint8_t slots[MT_CHANNEL_SLOTS];
    char text[32];
    char name[MT_CHANNEL_NAME_LEN + 4];

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    mt_model_lock(m);
    uint8_t count = mt_view_channels_active(m, slots);
    snprintf(text, sizeof(text), "%u of %u", count, MT_CHANNEL_SLOTS);
    mt_view_header_draw(canvas, "Channels", text);

    uint16_t rows = MT_CHANNELS_ACTIONS + count;
    if(vm->cursor >= rows) vm->cursor = rows - 1;
    if(vm->cursor < vm->top) vm->top = vm->cursor;
    if(vm->cursor >= vm->top + MT_VIEW_LIST_ROWS) vm->top = vm->cursor - MT_VIEW_LIST_ROWS + 1;

    for(uint16_t row = 0; row < MT_VIEW_LIST_ROWS && vm->top + row < rows; row++) {
        uint16_t i = vm->top + row;
        int32_t y = MT_VIEW_LIST_TOP + row * MT_VIEW_TEXT_EMOJI_ROW_H;
        int32_t base = y + MT_VIEW_TEXT_EMOJI_BASE;
        if(i == vm->cursor) {
            canvas_draw_box(canvas, 0, y, MT_CHANNELS_WIDTH, MT_VIEW_TEXT_EMOJI_ROW_H);
            canvas_set_color(canvas, ColorWhite);
        }
        if(i == 0) {
            canvas_draw_str(canvas, 1, base, "+ Join by NFC");
        } else if(i == 1) {
            canvas_draw_str(canvas, 1, base, "Share by NFC");
        } else if(i == 2) {
            canvas_draw_str(canvas, 1, base, "Band noise scan");
        } else {
            uint8_t slot = slots[i - MT_CHANNELS_ACTIONS];
            mt_model_channel_name(m, slot, name, sizeof(name));
            snprintf(text, sizeof(text), "#%s", name);
            canvas_draw_str(canvas, 1, base, text);
            canvas_draw_str_aligned(
                canvas,
                MT_CHANNELS_WIDTH - 2,
                base,
                AlignRight,
                AlignBottom,
                m->channel_roles[slot] == MT_CHANNEL_PRIMARY ? "primary" : "");
        }
        canvas_set_color(canvas, ColorBlack);
    }
    mt_model_unlock(m);

    if(rows > MT_VIEW_LIST_ROWS) {
        elements_scrollbar_pos(
            canvas,
            127,
            MT_VIEW_LIST_TOP,
            MT_VIEW_LIST_ROWS * MT_VIEW_TEXT_EMOJI_ROW_H,
            vm->cursor,
            rows);
    }
}

static bool mt_view_channels_input(InputEvent* event, void* context) {
    MtViewChannels* v = context;
    bool step = event->type == InputTypeShort || event->type == InputTypeRepeat;

    if(step && (event->key == InputKeyUp || event->key == InputKeyDown)) {
        with_view_model(
            v->view,
            MtViewChannelsModel * vm,
            {
                uint8_t slots[MT_CHANNEL_SLOTS];
                mt_model_lock(vm->model);
                uint16_t rows = MT_CHANNELS_ACTIONS + mt_view_channels_active(vm->model, slots);
                mt_model_unlock(vm->model);
                vm->cursor = event->key == InputKeyUp ? (vm->cursor + rows - 1) % rows :
                                                        (vm->cursor + 1) % rows;
            },
            true);
        return true;
    }
    if(event->type == InputTypeShort && event->key == InputKeyOk) {
        uint16_t cursor = 0;
        int16_t slot = -1;
        with_view_model(
            v->view,
            MtViewChannelsModel * vm,
            {
                uint8_t slots[MT_CHANNEL_SLOTS];
                mt_model_lock(vm->model);
                uint8_t count = mt_view_channels_active(vm->model, slots);
                mt_model_unlock(vm->model);
                cursor = vm->cursor;
                if(cursor >= MT_CHANNELS_ACTIONS && cursor - MT_CHANNELS_ACTIONS < count) {
                    slot = slots[cursor - MT_CHANNELS_ACTIONS];
                }
            },
            false);
        if(cursor == 0 && v->join_cb) v->join_cb(v->join_ctx);
        if(cursor == 1 && v->share_cb) v->share_cb(v->share_ctx);
        if(cursor == 2 && v->scan_cb) v->scan_cb(v->scan_ctx);
        if(slot >= 0 && v->compose_cb) v->compose_cb(v->compose_ctx, MT_BROADCAST, (uint8_t)slot);
        return true;
    }
    if(event->type == InputTypeShort && v->page_cb &&
       (event->key == InputKeyLeft || event->key == InputKeyRight)) {
        v->page_cb(v->page_ctx, event->key == InputKeyLeft ? -1 : 1);
        return true;
    }
    return false;
}

MtViewChannels* mt_view_channels_alloc(MtModel* model) {
    MtViewChannels* v = malloc(sizeof(MtViewChannels));
    memset(v, 0, sizeof(MtViewChannels));
    v->view = view_alloc();
    view_allocate_model(v->view, ViewModelTypeLocking, sizeof(MtViewChannelsModel));
    with_view_model(
        v->view,
        MtViewChannelsModel * vm,
        {
            vm->model = model;
            vm->cursor = MT_CHANNELS_ACTIONS; // the first channel
            vm->top = 0;
        },
        false);
    view_set_context(v->view, v);
    view_set_draw_callback(v->view, mt_view_channels_draw);
    view_set_input_callback(v->view, mt_view_channels_input);
    return v;
}

void mt_view_channels_free(MtViewChannels* v) {
    furi_check(v);
    view_free(v->view);
    free(v);
}

View* mt_view_channels_get_view(MtViewChannels* v) {
    return v->view;
}

void mt_view_channels_set_join_callback(
    MtViewChannels* v,
    MtViewChannelsActionCallback callback,
    void* context) {
    v->join_cb = callback;
    v->join_ctx = context;
}

void mt_view_channels_set_share_callback(
    MtViewChannels* v,
    MtViewChannelsActionCallback callback,
    void* context) {
    v->share_cb = callback;
    v->share_ctx = context;
}

void mt_view_channels_set_scan_callback(
    MtViewChannels* v,
    MtViewChannelsActionCallback callback,
    void* context) {
    v->scan_cb = callback;
    v->scan_ctx = context;
}

void mt_view_channels_set_compose_callback(
    MtViewChannels* v,
    MtViewComposeCallback callback,
    void* context) {
    v->compose_cb = callback;
    v->compose_ctx = context;
}

void mt_view_channels_set_page_callback(
    MtViewChannels* v,
    MtViewPageCallback callback,
    void* context) {
    v->page_cb = callback;
    v->page_ctx = context;
}

void mt_view_channels_update(MtViewChannels* v) {
    with_view_model(v->view, MtViewChannelsModel * vm, { UNUSED(vm); }, true);
}

uint16_t mt_view_channels_get_cursor(MtViewChannels* v) {
    uint16_t cursor = 0;
    with_view_model(v->view, MtViewChannelsModel * vm, { cursor = vm->cursor; }, false);
    return cursor;
}

void mt_view_channels_set_cursor(MtViewChannels* v, uint16_t cursor) {
    // The draw keeps it on a row there is.
    with_view_model(v->view, MtViewChannelsModel * vm, { vm->cursor = cursor; }, true);
}
