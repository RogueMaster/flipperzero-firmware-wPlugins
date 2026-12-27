// SPDX-License-Identifier: GPL-3.0-only
#include "mt_view_nodes.h"
#include "mt_prof.h"
#include "mt_view_sig.h"
#include "mt_view_frame.h"
#include "mt_text.h"
#include "mt_view_header.h"
#include "mt_view_text.h"

#include <gui/elements.h>

#define MT_NODES_WIDTH  123 // the scrollbar has the rest
#define MT_NODES_NAME_X MT_VIEW_TEXT_SHORT_COLUMN

struct MtViewNodes {
    View* view;
    volatile bool shown; // between its enter and its exit: updates are for nothing else
    uint32_t sig; // what was on the screen at the last redraw
    uint32_t drawn_tick; // and when
    MtViewNodesSelectCallback select_cb;
    void* select_ctx;
    MtViewNodesAddCallback add_cb;
    void* add_ctx;
    MtViewPageCallback page_cb;
    void* page_ctx;
};

typedef struct {
    MtModel* model;
    // The selection is a node, not a row: the list reorders as nodes are heard,
    // and the cursor stays on the node it was put on.
    uint32_t selected;
    bool on_add; // the cursor is on the first row, "+ Add contact (NFC)", not on a node
    uint16_t top;
} MtViewNodesModel;

#define MT_NODES_ADD_ROW "+ Add contact (NFC)"

// Call with the model lock held. The selected node's place in order[]; the first node
// is selected when the selected one is gone (or none was yet).
static uint16_t mt_view_nodes_cursor(MtViewNodesModel* vm, const uint8_t* order, uint16_t count) {
    for(uint16_t i = 0; i < count; i++) {
        if(mt_model_node(vm->model, order[i])->num == vm->selected) return i;
    }
    vm->selected = count ? mt_model_node(vm->model, order[0])->num : 0;
    return 0;
}

static void mt_view_nodes_draw_body(Canvas* canvas, void* _model);
static void mt_view_nodes_draw(Canvas* canvas, void* _model) {
    uint32_t t0 = mt_prof_start();
    MtViewNodesModel* vm = _model;
    uint32_t key = mt_sig_lists_key(vm->model, vm, sizeof(*vm));
    if(!mt_frame_reuse(canvas, MtFrameNodes, key)) {
        mt_view_nodes_draw_body(canvas, _model);
        mt_frame_keep(canvas, MtFrameNodes, key);
    }
    mt_prof_end(MtProfDrawNodes, t0);
}

static void mt_view_nodes_draw_body(Canvas* canvas, void* _model) {
    MtViewNodesModel* vm = _model;
    MtModel* m = vm->model;
    uint8_t order[MT_MAX_NODES];
    char text[MT_LONG_NAME_LEN];

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    mt_model_lock(m);
    uint16_t count = mt_model_sorted(m, order);
    uint32_t now = mt_model_now(m);
    uint16_t online = 0;
    for(uint16_t i = 0; i < count; i++) {
        const MtNode* n = mt_model_node(m, i);
        if(n->last_heard && now - n->last_heard < MT_ONLINE_SECONDS) online++;
    }

    snprintf(text, sizeof(text), "%u online / %u", online, count);
    mt_view_header_draw(canvas, "Nodes", text);

    if(!count) {
        canvas_draw_str(
            canvas, 0, 30, m->link == MtLinkNoRadio ? "No radio." : "Waiting for the node list...");
        mt_model_unlock(m);
        return;
    }

    // Row 0 is the add row, row i the node i - 1.
    uint16_t rows = count + 1;
    uint16_t cursor = vm->on_add ? 0 : mt_view_nodes_cursor(vm, order, count) + 1;
    if(cursor < vm->top) vm->top = cursor;
    if(cursor >= vm->top + MT_VIEW_LIST_ROWS) vm->top = cursor - MT_VIEW_LIST_ROWS + 1;
    if(vm->top + MT_VIEW_LIST_ROWS > rows) {
        vm->top = rows > MT_VIEW_LIST_ROWS ? rows - MT_VIEW_LIST_ROWS : 0;
    }

    for(uint16_t row = 0; row < MT_VIEW_LIST_ROWS && vm->top + row < rows; row++) {
        uint16_t i = vm->top + row;
        int32_t y = MT_VIEW_LIST_TOP + row * MT_VIEW_TEXT_EMOJI_ROW_H;
        int32_t base = y + MT_VIEW_TEXT_EMOJI_BASE;

        if(i == cursor) {
            canvas_draw_box(canvas, 0, y, MT_NODES_WIDTH, MT_VIEW_TEXT_EMOJI_ROW_H);
            canvas_set_color(canvas, ColorWhite);
        }
        if(i == 0) {
            canvas_draw_str(canvas, 1, base, MT_NODES_ADD_ROW);
        } else {
            const MtNode* n = mt_model_node(m, order[i - 1]);
            const char* short_name = mt_model_node_short(m, n);
            mt_view_text_draw_short(canvas, 1, y, short_name);

            if(n->num == m->my_node_num) {
                snprintf(text, sizeof(text), "this");
            } else {
                mt_text_age(text, sizeof(text), now, n->last_heard);
            }
            uint16_t age_width = canvas_string_width(canvas, text);
            canvas_draw_str_aligned(
                canvas, MT_NODES_WIDTH - 2, base, AlignRight, AlignBottom, text);

            const char* long_name = mt_model_node_long(m, n);
            mt_view_text_draw(
                canvas,
                MT_NODES_NAME_X,
                y,
                MT_VIEW_TEXT_EMOJI_ROW_H,
                long_name,
                mt_view_text_fit(
                    canvas, long_name, MT_NODES_WIDTH - 2 - age_width - 4 - MT_NODES_NAME_X));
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
            cursor,
            rows);
    }
}

static bool mt_view_nodes_input(InputEvent* event, void* context) {
    MtViewNodes* v = context;
    bool step = event->type == InputTypeShort || event->type == InputTypeRepeat;

    if(step && (event->key == InputKeyUp || event->key == InputKeyDown)) {
        with_view_model(
            v->view,
            MtViewNodesModel * vm,
            {
                uint8_t order[MT_MAX_NODES];
                mt_model_lock(vm->model);
                uint16_t count = mt_model_sorted(vm->model, order);
                if(count) {
                    uint16_t rows = count + 1; // the add row, then the nodes
                    uint16_t cursor = vm->on_add ? 0 : mt_view_nodes_cursor(vm, order, count) + 1;
                    // Wraps at both ends, as the Flipper's own menus do.
                    cursor = event->key == InputKeyUp ? (cursor + rows - 1) % rows :
                                                        (cursor + 1) % rows;
                    vm->on_add = cursor == 0;
                    if(cursor) vm->selected = mt_model_node(vm->model, order[cursor - 1])->num;
                }
                mt_model_unlock(vm->model);
            },
            true);
        return true;
    }

    if(event->type == InputTypeShort && event->key == InputKeyOk) {
        uint32_t selected = 0;
        bool on_add = false;
        with_view_model(
            v->view,
            MtViewNodesModel * vm,
            {
                selected = vm->selected;
                on_add = vm->on_add;
            },
            false);
        if(on_add) {
            if(v->add_cb) v->add_cb(v->add_ctx);
        } else if(selected && v->select_cb) {
            v->select_cb(v->select_ctx, selected);
        }
        return true;
    }

    if(event->type == InputTypeLong && event->key == InputKeyOk) {
        if(v->add_cb) v->add_cb(v->add_ctx);
        return true;
    }

    if(event->type == InputTypeShort && v->page_cb &&
       (event->key == InputKeyLeft || event->key == InputKeyRight)) {
        v->page_cb(v->page_ctx, event->key == InputKeyLeft ? -1 : 1);
        return true;
    }
    return false;
}

static void mt_view_nodes_enter(void* context) {
    mt_frame_forget();
    MtViewNodes* v = context;
    v->shown = true;
}

static void mt_view_nodes_exit(void* context) {
    MtViewNodes* v = context;
    v->shown = false;
}

MtViewNodes* mt_view_nodes_alloc(MtModel* model) {
    MtViewNodes* v = malloc(sizeof(MtViewNodes));
    v->sig = 0;
    v->shown = false;
    v->drawn_tick = 0;
    v->select_cb = NULL;
    v->select_ctx = NULL;
    v->page_cb = NULL;
    v->page_ctx = NULL;
    v->view = view_alloc();
    view_allocate_model(v->view, ViewModelTypeLocking, sizeof(MtViewNodesModel));
    with_view_model(
        v->view,
        MtViewNodesModel * vm,
        {
            vm->model = model;
            vm->selected = 0;
            vm->on_add = false;
            vm->top = 0;
        },
        false);
    view_set_context(v->view, v);
    view_set_enter_callback(v->view, mt_view_nodes_enter);
    view_set_exit_callback(v->view, mt_view_nodes_exit);
    view_set_draw_callback(v->view, mt_view_nodes_draw);
    view_set_input_callback(v->view, mt_view_nodes_input);
    return v;
}

void mt_view_nodes_free(MtViewNodes* v) {
    furi_check(v);
    view_free(v->view);
    free(v);
}

View* mt_view_nodes_get_view(MtViewNodes* v) {
    return v->view;
}

void mt_view_nodes_set_select_callback(
    MtViewNodes* v,
    MtViewNodesSelectCallback callback,
    void* context) {
    v->select_cb = callback;
    v->select_ctx = context;
}

void mt_view_nodes_set_page_callback(MtViewNodes* v, MtViewPageCallback callback, void* context) {
    v->page_cb = callback;
    v->page_ctx = context;
}

void mt_view_nodes_update(MtViewNodes* v) {
    // (A commit of a screen that is not on it still redraws the one that is.)
    if(!v->shown) return;
    MT_VIEW_UPDATE_IF_CHANGED(v->view, v->sig, v->drawn_tick, MtViewNodesModel, mt_sig_lists(m));
}

void mt_view_nodes_select(MtViewNodes* v, uint32_t node_num) {
    with_view_model(
        v->view,
        MtViewNodesModel * vm,
        {
            vm->selected = node_num;
            vm->on_add = false;
        },
        false);
}

void mt_view_nodes_set_add_callback(MtViewNodes* v, MtViewNodesAddCallback callback, void* context) {
    v->add_cb = callback;
    v->add_ctx = context;
}
