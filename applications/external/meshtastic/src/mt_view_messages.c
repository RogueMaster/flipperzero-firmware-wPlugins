// SPDX-License-Identifier: GPL-3.0-only
#include "mt_view_messages.h"
#include "mt_prof.h"
#include "mt_view_sig.h"
#include "mt_view_frame.h"
#include "mt_text.h"
#include "mt_view_chirpy.h"
#include "mt_view_text.h"

#include <gui/elements.h>

#define MT_MESSAGES_WIDTH      123 // the scrollbar has the rest
#define MT_MESSAGES_TEXT_X     MT_VIEW_TEXT_SHORT_COLUMN
#define MT_MESSAGES_REACTION_W 16 // an emoji and a little air

struct MtViewMessages {
    View* view;
    volatile bool shown; // between its enter and its exit: updates are for nothing else
    uint32_t sig; // what was on the screen at the last redraw
    uint32_t drawn_tick; // and when
    MtViewMessagesSelectCallback select_cb;
    void* select_ctx;
    MtViewPageCallback page_cb;
    void* page_ctx;
    MtViewComposeCallback compose_cb;
    void* compose_ctx;
};

typedef struct {
    MtModel* model;
    // The selected message's seq, so the cursor stays on it as new ones push it down.
    // 0 = the newest, whichever that is: the cursor stays at the top until it is moved.
    uint32_t selected;
    uint16_t top;
} MtViewMessagesModel;

// Call with the model lock held. The selected message's place, 0 being the newest.
static uint16_t mt_view_messages_cursor(MtViewMessagesModel* vm) {
    int32_t i = mt_model_message_index(vm->model, vm->selected);
    if(i < 0) {
        vm->selected = 0; // none chosen, or it has left the ring
        return 0;
    }
    return (uint16_t)i;
}

// Call with the model lock held. A message's row: its text as the list shows it (a
// channel message is just its text; a direct one is marked, "> " when it came to us,
// "@name " when we sent it) and what stands at the right (its age, or how sending goes).
// Returns how much of the text fits between the two.
static size_t mt_view_messages_row(
    Canvas* canvas,
    MtModel* m,
    const MtMessage* msg,
    uint32_t now,
    char text[MT_MESSAGE_LEN + 8],
    char age[8]) {
    if(msg->status == MtMessageSending) {
        snprintf(age, 8, "...");
    } else if(msg->status == MtMessageFailed) {
        snprintf(age, 8, "fail");
    } else {
        mt_text_age(age, 8, now, msg->rx_time);
    }
    if(msg->to == MT_BROADCAST) {
        snprintf(text, MT_MESSAGE_LEN + 8, "%s", msg->text);
    } else if(msg->status == MtMessageReceived) {
        snprintf(text, MT_MESSAGE_LEN + 8, "> %s", msg->text);
    } else {
        const MtNode* to = mt_model_node_find(m, msg->to);
        if(to) {
            snprintf(text, MT_MESSAGE_LEN + 8, "@%s %s", to->short_name, msg->text);
        } else {
            snprintf(text, MT_MESSAGE_LEN + 8, "@%04lx %s", msg->to & 0xFFFF, msg->text);
        }
    }
    uint16_t room =
        MT_MESSAGES_WIDTH - 2 - canvas_string_width(canvas, age) - 4 - MT_MESSAGES_TEXT_X;
    if(msg->reaction_count && room > MT_MESSAGES_REACTION_W) room -= MT_MESSAGES_REACTION_W;
    return mt_view_text_fit(canvas, text, room);
}

static void mt_view_messages_draw_body(Canvas* canvas, void* _model);
static void mt_view_messages_draw(Canvas* canvas, void* _model) {
    uint32_t t0 = mt_prof_start();
    MtViewMessagesModel* vm = _model;
    uint32_t key = mt_sig_lists_key(vm->model, vm, sizeof(*vm));
    if(!mt_frame_reuse(canvas, MtFrameMessages, key)) {
        mt_view_messages_draw_body(canvas, _model);
        mt_frame_keep(canvas, MtFrameMessages, key);
    }
    mt_prof_end(MtProfDrawMessages, t0);
}

static void mt_view_messages_draw_body(Canvas* canvas, void* _model) {
    MtViewMessagesModel* vm = _model;
    MtModel* m = vm->model;
    char text[MT_MESSAGE_LEN + 8]; // room for the "@name " of a sent direct message
    char age[8];

    canvas_clear(canvas);

    mt_model_lock(m);
    uint16_t count = m->message_count;
    m->read_seq = m->message_seq; // on the screen now: none of them is new any more
    if(count) {
        snprintf(text, sizeof(text), "%lu", m->message_seq);
    } else {
        text[0] = '\0';
    }
    mt_view_header_draw(canvas, "Messages", text);

    if(!count) {
        MtLinkState link = m->link;
        mt_model_unlock(m);
        if(link == MtLinkNoRadio) {
            canvas_draw_str(canvas, 0, 25, "No radio.");
        } else {
            canvas_draw_str(canvas, 0, 25, "No messages yet.");
            canvas_draw_str(canvas, 0, 41, "Hold OK to send");
            canvas_draw_str(canvas, 0, 51, "a canned one.");
        }
        mt_view_chirpy_draw(canvas, MT_CHIRPY_X, false);
        return;
    }

    uint16_t cursor = mt_view_messages_cursor(vm);
    uint32_t now = mt_model_now(m);
    if(cursor < vm->top) vm->top = cursor;
    if(cursor >= vm->top + MT_VIEW_LIST_ROWS) vm->top = cursor - MT_VIEW_LIST_ROWS + 1;
    if(vm->top + MT_VIEW_LIST_ROWS > count) {
        vm->top = count > MT_VIEW_LIST_ROWS ? count - MT_VIEW_LIST_ROWS : 0;
    }

    for(uint16_t row = 0; row < MT_VIEW_LIST_ROWS && vm->top + row < count; row++) {
        const MtMessage* msg = mt_model_message_at(m, vm->top + row);
        size_t fit = mt_view_messages_row(canvas, m, msg, now, text, age);
        int32_t y = MT_VIEW_LIST_TOP + row * MT_VIEW_TEXT_EMOJI_ROW_H;
        int32_t base = y + MT_VIEW_TEXT_EMOJI_BASE;

        if(vm->top + row == cursor) {
            canvas_draw_box(canvas, 0, y, MT_MESSAGES_WIDTH, MT_VIEW_TEXT_EMOJI_ROW_H);
            canvas_set_color(canvas, ColorWhite);
        }

        const MtNode* from = mt_model_node_find(m, msg->from);
        if(from) {
            const char* short_name = mt_model_node_short(m, from);
            mt_view_text_draw_short(canvas, 1, y, short_name);
        } else {
            char id[8];
            snprintf(id, sizeof(id), "%04lx", msg->from & 0xFFFF);
            mt_view_text_draw_short(canvas, 1, y, id);
        }
        canvas_draw_str_aligned(canvas, MT_MESSAGES_WIDTH - 2, base, AlignRight, AlignBottom, age);
        mt_view_text_draw(canvas, MT_MESSAGES_TEXT_X, y, MT_VIEW_TEXT_EMOJI_ROW_H, text, fit);
        if(msg->reaction_count) {
            // Someone reacted: the first emoji they used ("+" for one with no picture),
            // before the age. The message's page has them all.
            char reaction[3] = "+";
            if(msg->reactions[0]) {
                uint16_t index = msg->reactions[0] - 1;
                reaction[0] = (char)(0x80 | (index >> 7));
                reaction[1] = (char)(0x80 | (index & 0x7F));
                reaction[2] = '\0';
            }
            mt_view_text_draw(
                canvas,
                MT_MESSAGES_WIDTH - 2 - canvas_string_width(canvas, age) - MT_MESSAGES_REACTION_W,
                y,
                MT_VIEW_TEXT_EMOJI_ROW_H,
                reaction,
                strlen(reaction));
        }
        canvas_set_color(canvas, ColorBlack);
    }
    mt_model_unlock(m);

    if(count > MT_VIEW_LIST_ROWS) {
        elements_scrollbar_pos(
            canvas,
            127,
            MT_VIEW_LIST_TOP,
            MT_VIEW_LIST_ROWS * MT_VIEW_TEXT_EMOJI_ROW_H,
            cursor,
            count);
    }
}

static bool mt_view_messages_input(InputEvent* event, void* context) {
    MtViewMessages* v = context;
    bool step = event->type == InputTypeShort || event->type == InputTypeRepeat;

    if(step && (event->key == InputKeyUp || event->key == InputKeyDown)) {
        with_view_model(
            v->view,
            MtViewMessagesModel * vm,
            {
                mt_model_lock(vm->model);
                uint16_t count = vm->model->message_count;
                if(count) {
                    uint16_t cursor = mt_view_messages_cursor(vm);
                    cursor = event->key == InputKeyUp ? (cursor + count - 1) % count :
                                                        (cursor + 1) % count;
                    // At the top the cursor follows the newest again.
                    vm->selected = cursor ? mt_model_message_at(vm->model, cursor)->seq : 0;
                }
                mt_model_unlock(vm->model);
            },
            true);
        return true;
    }

    if(event->type == InputTypeShort && event->key == InputKeyOk) {
        uint32_t seq = 0;
        with_view_model(
            v->view,
            MtViewMessagesModel * vm,
            {
                mt_model_lock(vm->model);
                const MtMessage* msg = mt_model_message_at(vm->model, mt_view_messages_cursor(vm));
                if(msg) seq = msg->seq;
                mt_model_unlock(vm->model);
            },
            false);
        if(seq && v->select_cb) v->select_cb(v->select_ctx, seq);
        return true;
    }

    if(event->type == InputTypeLong && event->key == InputKeyOk) {
        if(v->compose_cb) v->compose_cb(v->compose_ctx, MT_BROADCAST, 0);
        return true;
    }

    if(event->type == InputTypeShort && v->page_cb &&
       (event->key == InputKeyLeft || event->key == InputKeyRight)) {
        v->page_cb(v->page_ctx, event->key == InputKeyLeft ? -1 : 1);
        return true;
    }
    return false;
}

static void mt_view_messages_enter(void* context) {
    mt_frame_forget();
    MtViewMessages* v = context;
    v->shown = true;
}

static void mt_view_messages_exit(void* context) {
    MtViewMessages* v = context;
    v->shown = false;
}

MtViewMessages* mt_view_messages_alloc(MtModel* model) {
    MtViewMessages* v = malloc(sizeof(MtViewMessages));
    memset(v, 0, sizeof(MtViewMessages));
    v->view = view_alloc();
    view_allocate_model(v->view, ViewModelTypeLocking, sizeof(MtViewMessagesModel));
    with_view_model(
        v->view,
        MtViewMessagesModel * vm,
        {
            vm->model = model;
            vm->selected = 0;
            vm->top = 0;
        },
        false);
    view_set_context(v->view, v);
    view_set_enter_callback(v->view, mt_view_messages_enter);
    view_set_exit_callback(v->view, mt_view_messages_exit);
    view_set_draw_callback(v->view, mt_view_messages_draw);
    view_set_input_callback(v->view, mt_view_messages_input);
    return v;
}

void mt_view_messages_free(MtViewMessages* v) {
    furi_check(v);
    view_free(v->view);
    free(v);
}

View* mt_view_messages_get_view(MtViewMessages* v) {
    return v->view;
}

void mt_view_messages_set_select_callback(
    MtViewMessages* v,
    MtViewMessagesSelectCallback callback,
    void* context) {
    v->select_cb = callback;
    v->select_ctx = context;
}

void mt_view_messages_set_page_callback(
    MtViewMessages* v,
    MtViewPageCallback callback,
    void* context) {
    v->page_cb = callback;
    v->page_ctx = context;
}

void mt_view_messages_set_compose_callback(
    MtViewMessages* v,
    MtViewComposeCallback callback,
    void* context) {
    v->compose_cb = callback;
    v->compose_ctx = context;
}

void mt_view_messages_show_newest(MtViewMessages* v) {
    with_view_model(
        v->view,
        MtViewMessagesModel * vm,
        {
            vm->selected = 0;
            vm->top = 0;
        },
        true);
}

void mt_view_messages_update(MtViewMessages* v) {
    // (A commit of a screen that is not on it still redraws the one that is.)
    if(!v->shown) return;
    MT_VIEW_UPDATE_IF_CHANGED(
        v->view, v->sig, v->drawn_tick, MtViewMessagesModel, mt_sig_lists(m));
}
