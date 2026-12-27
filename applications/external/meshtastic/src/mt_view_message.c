// SPDX-License-Identifier: GPL-3.0-only
#include "mt_view_message.h"
#include "mt_prof.h"
#include "mt_view_sig.h"
#include "mt_view_frame.h"
#include "mt_text.h"
#include "mt_view_header.h"
#include "mt_view_text.h"

#include <gui/elements.h>

#define MT_MESSAGE_ROWS        4
#define MT_MESSAGE_ROW_H       10
#define MT_MESSAGE_TEXT_TOP    24 // under the header and the "where and when" line
#define MT_MESSAGE_TEXT_BOTTOM 64
#define MT_MESSAGE_MAX_LINES   32

struct MtViewMessage {
    View* view;
    volatile bool shown; // between its enter and its exit: updates are for nothing else
    uint32_t sig; // what was on the screen at the last redraw
    uint32_t drawn_tick; // and when
    MtViewComposeCallback compose_cb;
    void* compose_ctx;
};

typedef struct {
    MtModel* model;
    uint32_t seq;
    uint8_t scroll; // first text line shown
    uint8_t max_scroll; // set by the draw, which knows how the text wraps
} MtViewMessageModel;

// Breaks text into lines no wider than width, at spaces where there are any.
// Fills start[] and len[] (max entries each); returns the number of lines.
static uint8_t mt_view_message_wrap(
    Canvas* canvas,
    const char* text,
    uint16_t width,
    uint8_t* start,
    uint8_t* len,
    uint8_t max) {
    uint8_t lines = 0;
    size_t pos = 0;
    while(text[pos] && lines < max) {
        while(text[pos] == ' ')
            pos++;
        if(!text[pos]) break;
        size_t end = pos; // one past the last character that fits
        size_t last_space = 0;
        uint16_t w = 0;
        while(text[end]) {
            size_t step = mt_text_emoji_at(text + end, NULL) ? 2 : 1; // an emoji is two bytes
            w += mt_view_text_width(canvas, text + end, step);
            if(w > width) break;
            if(text[end] == ' ') last_space = end;
            end += step;
        }
        // Mid-word at the edge: back to the last space, unless the word alone is too long.
        if(text[end] && text[end] != ' ' && last_space > pos) end = last_space;
        // A glyph wider than the line: never stand still.
        if(end == pos) end = pos + (mt_text_emoji_at(text + pos, NULL) ? 2 : 1);
        start[lines] = (uint8_t)pos;
        len[lines] = (uint8_t)(end - pos);
        lines++;
        pos = end;
    }
    return lines;
}

static void mt_view_message_draw_body(Canvas* canvas, void* _model);
static void mt_view_message_draw(Canvas* canvas, void* _model) {
    uint32_t t0 = mt_prof_start();
    MtViewMessageModel* vm = _model;
    uint32_t key = mt_sig_lists_key(vm->model, vm, sizeof(*vm));
    if(!mt_frame_reuse(canvas, MtFrameMessage, key)) {
        mt_view_message_draw_body(canvas, _model);
        mt_frame_keep(canvas, MtFrameMessage, key);
    }
    mt_prof_end(MtProfDrawMessage, t0);
}

static void mt_view_message_draw_body(Canvas* canvas, void* _model) {
    MtViewMessageModel* vm = _model;
    MtModel* m = vm->model;
    char line[MT_MESSAGE_LEN];
    char age[8];
    uint8_t start[MT_MESSAGE_MAX_LINES];
    uint8_t len[MT_MESSAGE_MAX_LINES];

    canvas_clear(canvas);

    mt_model_lock(m);
    int32_t index = mt_model_message_index(m, vm->seq);
    const MtMessage* msg = index >= 0 ? mt_model_message_at(m, (uint16_t)index) : NULL;
    if(!msg) {
        // Newer messages pushed it out (the newest MT_MAX_MESSAGES are kept).
        mt_view_header_draw(canvas, "Message", NULL);
        canvas_draw_str(canvas, 0, 25, "No longer kept.");
        mt_model_unlock(m);
        return;
    }

    const MtNode* from = mt_model_node_find(m, msg->from);
    if(from) {
        mt_view_header_draw(canvas, from->long_name, NULL);
    } else {
        snprintf(line, sizeof(line), "!%08lx", msg->from);
        mt_view_header_draw(canvas, line, NULL);
    }

    // Where it was said and when: "#LongFast  5m", or "Direct  5m" for one sent to this
    // radio. One of ours: who it went to and how that went, "To #LongFast  delivered".
    mt_text_age(age, sizeof(age), mt_model_now(m), msg->rx_time);
    char where[MT_CHANNEL_NAME_LEN + 4];
    if(msg->to == MT_BROADCAST) {
        where[0] = '#';
        mt_model_channel_name(m, msg->channel, where + 1, sizeof(where) - 1);
    } else if(msg->status == MtMessageReceived) {
        snprintf(where, sizeof(where), "Direct");
    } else {
        const MtNode* to = mt_model_node_find(m, msg->to);
        if(to) {
            snprintf(where, sizeof(where), "%s", to->short_name);
        } else {
            snprintf(where, sizeof(where), "%04lx", msg->to & 0xFFFF);
        }
    }
    if(msg->status == MtMessageReceived) {
        snprintf(line, sizeof(line), "%s  %s", where, age);
    } else {
        snprintf(
            line,
            sizeof(line),
            "To %s  %s",
            where,
            msg->status == MtMessageSending   ? "sending..." :
            msg->status == MtMessageDelivered ? "delivered" :
                                                "failed");
    }
    canvas_draw_str(canvas, 0, 22, line);
    snprintf(line, sizeof(line), "%ld/%u", index + 1, m->message_count);
    canvas_draw_str_aligned(canvas, 127, 22, AlignRight, AlignBottom, line);

    uint8_t lines = mt_view_message_wrap(canvas, msg->text, 122, start, len, MT_MESSAGE_MAX_LINES);
    // A message with an emoji has all its lines tall, so they stay even: three fit,
    // against four of only letters.
    bool tall = mt_text_has_emoji(msg->text, MT_MESSAGE_LEN);
    uint8_t row_h = tall ? MT_VIEW_TEXT_EMOJI_ROW_H : MT_VIEW_TEXT_ROW_H;
    // The reactions others gave it have the bottom row: each emoji once, and how many
    // reactions there were when that is more than the emoji shown.
    int32_t bottom = MT_MESSAGE_TEXT_BOTTOM;
    if(msg->reaction_count) {
        bottom -= MT_VIEW_TEXT_EMOJI_ROW_H;
        size_t n = 0;
        uint16_t shown = 0;
        for(uint8_t r = 0; r < MT_MESSAGE_REACTIONS && msg->reactions[r]; r++, shown++) {
            uint16_t index = msg->reactions[r] - 1;
            line[n++] = (char)(0x80 | (index >> 7));
            line[n++] = (char)(0x80 | (index & 0x7F));
        }
        if(msg->reaction_count > shown || !shown) {
            n += snprintf(
                line + n, sizeof(line) - n, "%sx%u", shown ? " " : "", msg->reaction_count);
        }
        line[n] = '\0';
        mt_view_text_draw(canvas, 0, bottom, MT_VIEW_TEXT_EMOJI_ROW_H, line, n);
    }
    uint8_t rows = (uint8_t)((bottom - MT_MESSAGE_TEXT_TOP) / row_h);
    vm->max_scroll = lines > rows ? lines - rows : 0;
    if(vm->scroll > vm->max_scroll) vm->scroll = vm->max_scroll;
    for(uint8_t row = 0; row < rows && vm->scroll + row < lines; row++) {
        uint8_t i = vm->scroll + row;
        mt_view_text_draw(
            canvas, 0, MT_MESSAGE_TEXT_TOP + row * row_h, row_h, msg->text + start[i], len[i]);
    }
    mt_model_unlock(m);

    if(vm->max_scroll) {
        elements_scrollbar_pos(
            canvas,
            127,
            MT_MESSAGE_TEXT_TOP,
            MT_MESSAGE_ROWS * MT_MESSAGE_ROW_H,
            vm->scroll,
            vm->max_scroll + 1);
    }
}

static bool mt_view_message_input(InputEvent* event, void* context) {
    MtViewMessage* v = context;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;

    if(event->type == InputTypeShort && event->key == InputKeyOk) {
        uint32_t to = 0;
        uint8_t channel = 0;
        bool found = false;
        with_view_model(
            v->view,
            MtViewMessageModel * vm,
            {
                mt_model_lock(vm->model);
                int32_t index = mt_model_message_index(vm->model, vm->seq);
                const MtMessage* msg =
                    index >= 0 ? mt_model_message_at(vm->model, (uint16_t)index) : NULL;
                if(msg) {
                    found = true;
                    channel = msg->channel;
                    if(msg->to == MT_BROADCAST) {
                        to = MT_BROADCAST; // said on a channel: answer there
                    } else if(msg->status == MtMessageReceived) {
                        to = msg->from; // said to us: answer the sender
                    } else {
                        to = msg->to; // one of ours: another to the same node
                    }
                }
                mt_model_unlock(vm->model);
            },
            false);
        if(found && v->compose_cb) v->compose_cb(v->compose_ctx, to, channel);
        return true;
    }

    if(event->key == InputKeyUp || event->key == InputKeyDown) {
        with_view_model(
            v->view,
            MtViewMessageModel * vm,
            {
                if(event->key == InputKeyUp && vm->scroll) vm->scroll--;
                if(event->key == InputKeyDown && vm->scroll < vm->max_scroll) vm->scroll++;
            },
            true);
        return true;
    }

    if(event->key == InputKeyLeft || event->key == InputKeyRight) {
        with_view_model(
            v->view,
            MtViewMessageModel * vm,
            {
                mt_model_lock(vm->model);
                int32_t index = mt_model_message_index(vm->model, vm->seq);
                // Left: the newer one (up the list). Right: the older one. No wrapping,
                // so the ends can be felt.
                if(index >= 0) index += event->key == InputKeyLeft ? -1 : 1;
                const MtMessage* msg =
                    index >= 0 ? mt_model_message_at(vm->model, (uint16_t)index) : NULL;
                if(msg) {
                    vm->seq = msg->seq;
                    vm->scroll = 0;
                }
                mt_model_unlock(vm->model);
            },
            true);
        return true;
    }
    return false;
}

static void mt_view_message_enter(void* context) {
    mt_frame_forget();
    MtViewMessage* v = context;
    v->shown = true;
}

static void mt_view_message_exit(void* context) {
    MtViewMessage* v = context;
    v->shown = false;
}

MtViewMessage* mt_view_message_alloc(MtModel* model) {
    MtViewMessage* v = malloc(sizeof(MtViewMessage));
    memset(v, 0, sizeof(MtViewMessage));
    v->view = view_alloc();
    view_allocate_model(v->view, ViewModelTypeLocking, sizeof(MtViewMessageModel));
    with_view_model(
        v->view,
        MtViewMessageModel * vm,
        {
            vm->model = model;
            vm->seq = 0;
            vm->scroll = 0;
            vm->max_scroll = 0;
        },
        false);
    view_set_context(v->view, v);
    view_set_enter_callback(v->view, mt_view_message_enter);
    view_set_exit_callback(v->view, mt_view_message_exit);
    view_set_draw_callback(v->view, mt_view_message_draw);
    view_set_input_callback(v->view, mt_view_message_input);
    return v;
}

void mt_view_message_free(MtViewMessage* v) {
    furi_check(v);
    view_free(v->view);
    free(v);
}

View* mt_view_message_get_view(MtViewMessage* v) {
    return v->view;
}

void mt_view_message_set_compose_callback(
    MtViewMessage* v,
    MtViewComposeCallback callback,
    void* context) {
    v->compose_cb = callback;
    v->compose_ctx = context;
}

void mt_view_message_set_message(MtViewMessage* v, uint32_t message_seq) {
    with_view_model(
        v->view,
        MtViewMessageModel * vm,
        {
            vm->seq = message_seq;
            vm->scroll = 0;
        },
        true);
}

void mt_view_message_update(MtViewMessage* v) {
    // (A commit of a screen that is not on it still redraws the one that is.)
    if(!v->shown) return;
    MT_VIEW_UPDATE_IF_CHANGED(v->view, v->sig, v->drawn_tick, MtViewMessageModel, mt_sig_lists(m));
}
