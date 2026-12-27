// SPDX-License-Identifier: GPL-3.0-only
#include "mt_text.h"
#include "mt_view_trace.h"
#include "mt_view_chirpy.h"
#include "mt_view_header.h"

#include <gui/elements.h>

#define MT_TRACE_ROWS       5
#define MT_TRACE_ROW_H      10
#define MT_TRACE_TOP        14
// No answer in this time: said so. (The radio retries for about as long.)
#define MT_TRACE_TIMEOUT_MS (45 * 1000)
// me, 8 + 1 out, "Back", 8 + 1 back
#define MT_TRACE_MAX_LINES  (2 * (MT_TRACE_HOPS + 1) + 2)

struct MtViewTrace {
    View* view;
};

typedef struct {
    MtModel* model;
    uint16_t top;
} MtViewTraceModel;

#define MT_TRACE_NAME 11 // a long name stands in for an emoji short name, this much of it

// Call with the model lock held. A node's short name, its long name when the short one is an
// emoji (too tall for these rows), or the end of its number.
static void mt_view_trace_name(MtModel* m, uint32_t num, char* dst, size_t dst_size) {
    const MtNode* node = mt_model_node_find(m, num);
    const MtEmojiNames* e = node && node->emoji ? mt_model_emoji(m, num) : NULL;
    if(e && e->short_emoji[0] && node->long_name[0]) {
        strlcpy(dst, node->long_name, dst_size);
    } else if(node) {
        snprintf(dst, dst_size, "%s", node->short_name);
    } else {
        snprintf(dst, dst_size, "%04lx", (unsigned long)(num & 0xFFFF));
    }
}

// One leg's lines: each node the packet reached, and how well that node heard it.
static uint8_t mt_view_trace_leg(
    MtModel* m,
    char lines[][24],
    uint8_t n,
    const uint32_t* route,
    uint8_t route_count,
    const int8_t* snr,
    uint8_t snr_count,
    uint32_t end) {
    char name[MT_TRACE_NAME];
    if(route_count > MT_TRACE_HOPS) route_count = MT_TRACE_HOPS;
    for(uint8_t i = 0; i <= route_count; i++) {
        mt_view_trace_name(m, i < route_count ? route[i] : end, name, sizeof(name));
        if(i < snr_count && i < MT_TRACE_HOPS && snr[i] != MT_TRACE_SNR_UNKNOWN) {
            char db[8]; // "+12.5" at most: a quarter-dB byte
            mt_text_fixed(db, sizeof(db), (float)snr[i] / 4, 1, true);
            snprintf(lines[n++], 24, "> %-5s %s dB", name, db);
        } else {
            snprintf(lines[n++], 24, "> %s", name);
        }
    }
    return n;
}

static void mt_view_trace_draw(Canvas* canvas, void* _model) {
    MtViewTraceModel* vm = _model;
    MtModel* m = vm->model;
    char lines[MT_TRACE_MAX_LINES][24];
    char title[32];
    char name[MT_TRACE_NAME];

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    mt_model_lock(m);
    MtTrace trace = m->trace;
    mt_view_trace_name(m, trace.to, name, sizeof(name));
    uint8_t n = 0;
    if(trace.state == MtTraceDone) {
        char me[MT_TRACE_NAME];
        mt_view_trace_name(m, m->my_node_num, me, sizeof(me));
        snprintf(lines[n++], 24, "%s", me);
        n = mt_view_trace_leg(
            m,
            lines,
            n,
            trace.route,
            trace.route_count,
            trace.snr_towards,
            trace.snr_towards_count,
            trace.to);
        // The way back is known only when the nodes on it said so.
        if(trace.snr_back_count || trace.route_back_count) {
            snprintf(lines[n++], 24, "Back:");
            n = mt_view_trace_leg(
                m,
                lines,
                n,
                trace.route_back,
                trace.route_back_count,
                trace.snr_back,
                trace.snr_back_count,
                m->my_node_num);
        }
    }
    mt_model_unlock(m);

    snprintf(title, sizeof(title), "Route to %s", name);
    if(trace.state == MtTraceWaiting || trace.state == MtTraceNone) {
        bool late = furi_get_tick() - trace.started_tick > furi_ms_to_ticks(MT_TRACE_TIMEOUT_MS);
        mt_view_header_draw(canvas, name, NULL);
        if(late) {
            canvas_draw_str(canvas, 0, 24, "No answer.");
            canvas_draw_str(canvas, 0, 34, "Out of reach, or");
            canvas_draw_str(canvas, 0, 44, "it does not say.");
        } else {
            canvas_draw_str(canvas, 0, 24, "Asking the mesh");
            canvas_draw_str(canvas, 0, 34, "for the route...");
        }
        mt_view_chirpy_draw(canvas, MT_CHIRPY_X, !late);
        return;
    }
    mt_view_header_draw(canvas, title, NULL);
    if(trace.state == MtTraceFailed) {
        canvas_draw_str(canvas, 0, 24, "The radio could not send");
        canvas_draw_str(canvas, 0, 34, "the request.");
        return;
    }

    if(vm->top + MT_TRACE_ROWS > n) vm->top = n > MT_TRACE_ROWS ? n - MT_TRACE_ROWS : 0;
    for(uint8_t row = 0; row < MT_TRACE_ROWS && vm->top + row < n; row++) {
        canvas_draw_str(canvas, 0, MT_TRACE_TOP + row * MT_TRACE_ROW_H + 8, lines[vm->top + row]);
    }
    if(n > MT_TRACE_ROWS) {
        elements_scrollbar_pos(
            canvas,
            127,
            MT_TRACE_TOP,
            MT_TRACE_ROWS * MT_TRACE_ROW_H,
            vm->top,
            n - MT_TRACE_ROWS + 1);
    }
}

static bool mt_view_trace_input(InputEvent* event, void* context) {
    MtViewTrace* v = context;
    bool step = event->type == InputTypeShort || event->type == InputTypeRepeat;
    if(!step || (event->key != InputKeyUp && event->key != InputKeyDown)) return false;
    with_view_model(
        v->view,
        MtViewTraceModel * vm,
        {
            // The draw keeps it inside the list.
            if(event->key == InputKeyDown) {
                vm->top++;
            } else if(vm->top) {
                vm->top--;
            }
        },
        true);
    return true;
}

MtViewTrace* mt_view_trace_alloc(MtModel* model) {
    MtViewTrace* v = malloc(sizeof(MtViewTrace));
    v->view = view_alloc();
    view_allocate_model(v->view, ViewModelTypeLocking, sizeof(MtViewTraceModel));
    with_view_model(
        v->view,
        MtViewTraceModel * vm,
        {
            vm->model = model;
            vm->top = 0;
        },
        false);
    view_set_context(v->view, v);
    view_set_draw_callback(v->view, mt_view_trace_draw);
    view_set_input_callback(v->view, mt_view_trace_input);
    return v;
}

void mt_view_trace_free(MtViewTrace* v) {
    furi_check(v);
    view_free(v->view);
    free(v);
}

View* mt_view_trace_get_view(MtViewTrace* v) {
    return v->view;
}

void mt_view_trace_reset(MtViewTrace* v) {
    with_view_model(v->view, MtViewTraceModel * vm, { vm->top = 0; }, true);
}

void mt_view_trace_update(MtViewTrace* v) {
    with_view_model(v->view, MtViewTraceModel * vm, { UNUSED(vm); }, true);
}
