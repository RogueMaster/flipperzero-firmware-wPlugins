// SPDX-License-Identifier: GPL-3.0-only
// A screen's signature: a hash of what it shows. Its update redraws only when that changes,
// for a redraw costs half a million cycles or more, and the mesh changes something many
// times a second that is not on the screen at all.
#pragma once

#include "mt_model.h"
#include "mt_view_chirpy.h"

#define MT_SIG_START  2166136261u
// The most a screen is redrawn for the mesh: Chirpy's pace. A change that comes sooner is
// left for the next update, which is never far (the frame clock, or the second ticking on).
#define MT_SIG_MIN_MS MT_CHIRPY_FRAME_MS

// Whether a screen with this signature is to be redrawn now; when so, it becomes the one.
static inline bool mt_sig_due(uint32_t h, uint32_t* sig, uint32_t* drawn_tick) {
    if(h == *sig) return false;
    uint32_t now = furi_get_tick();
    if(*drawn_tick && now - *drawn_tick < furi_ms_to_ticks(MT_SIG_MIN_MS)) return false;
    *sig = h;
    *drawn_tick = now;
    return true;
}

static inline uint32_t mt_sig(uint32_t h, uint32_t v) {
    return (h ^ v) * 16777619u;
}

static inline uint32_t mt_sig_bytes(uint32_t h, const void* p, size_t n) {
    const uint8_t* b = p;
    while(n--)
        h = mt_sig(h, *b++);
    return h;
}

static inline uint32_t mt_sig_str(uint32_t h, const char* s) {
    while(s && *s)
        h = mt_sig(h, (uint8_t)*s++);
    return h;
}

// Call with the lock held. For the lists and the screens of one node or message: the counts
// and the newest message straight away, the rest (a signal, a reaction, an age) within the
// second, which ages count in anyway. And Chirpy's frames, on a screen with nothing on it.
static inline uint32_t mt_sig_lists(MtModel* m) {
    uint32_t h = MT_SIG_START;
    h = mt_sig(h, mt_model_now(m));
    h = mt_sig(h, (uint32_t)m->link);
    h = mt_sig(h, m->node_count);
    h = mt_sig(h, m->message_count);
    if(m->message_count) h = mt_sig(h, mt_model_message_at(m, 0)->seq);
    h = mt_sig(h, m->read_seq);
    if(!m->message_count || !m->node_count) h = mt_sig(h, furi_get_tick() / MT_CHIRPY_FRAME_MS);
    return h;
}

// A list screen's frame key (see mt_view_frame.h): the lists' signature and the view
// model's own bytes, as its update works them out.
static inline uint32_t mt_sig_lists_key(MtModel* m, const void* vm, size_t size) {
    mt_model_lock(m);
    uint32_t h = mt_sig_lists(m);
    mt_model_unlock(m);
    return mt_sig_bytes(h, vm, size);
}

// A view's update, redrawing only on a new signature: sig_expr is worked out with the view
// model held (vm) and the mesh model locked (m); the view model's own bytes (a cursor, a
// selection) go in too.
#define MT_VIEW_UPDATE_IF_CHANGED(view_ptr, sig_field, tick_field, ModelType, sig_expr)    \
    do {                                                                                   \
        bool mt_changed_ = false;                                                          \
        with_view_model(                                                                   \
            (view_ptr),                                                                    \
            ModelType* vm,                                                                 \
            {                                                                              \
                MtModel* m = vm->model;                                                    \
                mt_model_lock(m);                                                          \
                uint32_t mt_h_ = (sig_expr);                                               \
                mt_model_unlock(m);                                                        \
                mt_h_ = mt_sig_bytes(mt_h_, vm, sizeof(*vm));                              \
                mt_changed_ = mt_sig_due(mt_h_, &(sig_field), &(tick_field));              \
            },                                                                             \
            false);                                                                        \
        if(mt_changed_) with_view_model((view_ptr), ModelType* vm, { UNUSED(vm); }, true); \
    } while(0)
