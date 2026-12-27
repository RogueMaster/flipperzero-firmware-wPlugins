// SPDX-License-Identifier: GPL-3.0-only
#include "mt_view_node.h"
#include "mt_prof.h"
#include "mt_view_sig.h"
#include "mt_view_frame.h"
#include "mt_geo.h"
#include "mt_emoji.h"
#include "mt_text.h"
#include "mt_view_header.h"
#include "mt_view_text.h"

struct MtViewNode {
    View* view;
    volatile bool shown; // between its enter and its exit: updates are for nothing else
    uint32_t sig; // what was on the screen at the last redraw
    uint32_t drawn_tick; // and when
    MtViewComposeCallback compose_cb;
    void* compose_ctx;
    MtViewNodeMovedCallback moved_cb;
    void* moved_ctx;
    MtViewNodeTraceCallback trace_cb;
    void* trace_ctx;
    MtViewNodeShareCallback share_cb;
    void* share_ctx;
};

typedef struct {
    MtModel* model;
    uint32_t num;
    uint32_t fp_num; // the node fp_text is for
    char fp_text[16]; // its key's four emoji, as pairs (mt_text.h)
} MtViewNodeModel;

// Sixty-four emoji that are easy to tell apart and to say out loud: six bits each.
static const uint32_t mt_view_node_fp_emoji[64] = {
    0x1F436, 0x1F431, 0x1F42D, 0x1F439, 0x1F430, 0x1F98A, 0x1F43B, 0x1F43C, 0x1F428, 0x1F42F,
    0x1F981, 0x1F42E, 0x1F437, 0x1F438, 0x1F435, 0x1F414, 0x1F427, 0x1F426, 0x1F986, 0x1F989,
    0x1F434, 0x1F984, 0x1F41D, 0x1F41B, 0x1F98B, 0x1F40C, 0x1F41E, 0x1F422, 0x1F40D, 0x1F419,
    0x1F980, 0x1F420, 0x1F42C, 0x1F433, 0x1F988, 0x1F40A, 0x1F992, 0x1F418, 0x1F994, 0x1F335,
    0x1F332, 0x1F344, 0x1F33B, 0x1F319, 0x2B50,  0x1F525, 0x1F308, 0x2744,  0x26A1,  0x1F34E,
    0x1F34B, 0x1F34C, 0x1F349, 0x1F347, 0x1F353, 0x1F352, 0x1F955, 0x1F33D, 0x1F355, 0x1F369,
    0x1F388, 0x1F381, 0x1F511, 0x2693,
};

// The four emoji of a key's fingerprint (24 bits), as text with emoji pairs.
static void mt_view_node_fingerprint(const uint8_t fp[3], char out[16]) {
    uint32_t bits = ((uint32_t)fp[0] << 16) | ((uint32_t)fp[1] << 8) | fp[2];
    size_t n = 0;
    for(int i = 3; i >= 0; i--) {
        int32_t index = mt_emoji_lookup(NULL, mt_view_node_fp_emoji[(bits >> (i * 6)) & 63]);
        if(index < 0) {
            out[n++] = '?'; // without the emoji file there are no pictures
        } else {
            out[n++] = (char)(0x80 | (index >> 7));
            out[n++] = (char)(0x80 | (index & 0x7F));
        }
        out[n++] = ' ';
    }
    out[n] = '\0';
}

// The next line of the page, while there is room for one.
static void mt_view_node_line(Canvas* canvas, int32_t* y, uint8_t* room, const char* line) {
    if(!*room) return;
    canvas_draw_str(canvas, 0, *y, line);
    *y += 10;
    (*room)--;
}

// Add a part to a line of parts, two spaces between them.
static void mt_view_node_append(char* line, size_t size, const char* part) {
    if(line[0]) strlcat(line, "  ", size);
    strlcat(line, part, size);
}

static void mt_view_node_draw_body(Canvas* canvas, void* _model);
static void mt_view_node_draw(Canvas* canvas, void* _model) {
    uint32_t t0 = mt_prof_start();
    MtViewNodeModel* vm = _model;
    uint32_t key = mt_sig_lists_key(vm->model, vm, sizeof(*vm));
    if(!mt_frame_reuse(canvas, MtFrameNode, key)) {
        mt_view_node_draw_body(canvas, _model);
        mt_frame_keep(canvas, MtFrameNode, key);
    }
    mt_prof_end(MtProfDrawNode, t0);
}

static void mt_view_node_draw_body(Canvas* canvas, void* _model) {
    MtViewNodeModel* vm = _model;
    MtModel* m = vm->model;
    char line[48];
    char age[8];

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    mt_model_lock(m);
    const MtNode* n = mt_model_node_find(m, vm->num);
    if(!n) {
        // Its slot went to a node heard more recently (the table holds MT_MAX_NODES).
        mt_view_header_draw(canvas, "Node", NULL);
        canvas_draw_str(canvas, 0, 25, "No longer in the list.");
        mt_model_unlock(m);
        return;
    }
    bool mine = n->num == m->my_node_num;

    mt_view_header_draw(canvas, n->long_name, NULL);
    // Five lines fit. In this order, so what goes when a node says a lot is its channel use.
    int32_t y = 22;
    uint8_t room = 5;
    const MtEmojiNames* emoji = n->emoji ? mt_model_emoji(m, n->num) : NULL;
    if(emoji && emoji->short_emoji[0]) {
        // A short name with an emoji is a taller first line, which costs the last one.
        snprintf(line, sizeof(line), "%s  !%08lx", emoji->short_emoji, n->num);
        mt_view_text_draw(canvas, 0, y - 9, MT_VIEW_TEXT_EMOJI_ROW_H, line, strlen(line));
        y += MT_VIEW_TEXT_EMOJI_ROW_H;
        room--;
    } else {
        snprintf(
            line,
            sizeof(line),
            "%s  !%08lx%s",
            n->short_name,
            n->num,
            mt_model_is_friend(m, n->num) ? "  friend" :
            n->favorite                   ? "  fav" :
                                            "");
        mt_view_node_line(canvas, &y, &room, line);
    }
    if(n->has_key && room) {
        // The key as four emoji, to compare with what the other Flipper shows.
        if(vm->fp_num != n->num) {
            vm->fp_num = n->num;
            mt_view_node_fingerprint(n->key_fp, vm->fp_text);
        }
        canvas_draw_str(canvas, 0, y, "Key");
        mt_view_text_draw(
            canvas, 24, y - 9, MT_VIEW_TEXT_EMOJI_ROW_H, vm->fp_text, strlen(vm->fp_text));
        y += MT_VIEW_TEXT_EMOJI_ROW_H;
        room--;
    }

    if(mine) {
        snprintf(line, sizeof(line), "This radio   OK: more");
    } else {
        mt_text_age(age, sizeof(age), mt_model_now(m), n->last_heard);
        if(!n->last_heard) {
            snprintf(line, sizeof(line), "Never heard");
        } else if(n->hops_away == 0) {
            char snr[12];
            mt_text_fixed(snr, sizeof(snr), n->snr, 1, false);
            snprintf(line, sizeof(line), "Heard %s  direct  %sdB", age, snr);
        } else if(n->hops_away > 0) {
            snprintf(
                line,
                sizeof(line),
                "Heard %s  %d hop%s",
                age,
                n->hops_away,
                n->hops_away == 1 ? "" : "s");
        } else {
            snprintf(line, sizeof(line), "Heard %s", age);
        }
    }
    mt_view_node_line(canvas, &y, &room, line);

    // How far and which way from this radio, when both say where they are.
    const MtNode* me = mt_model_my_node(m);
    if(!mine && me && me->has_position && n->has_position) {
        const char* compass = "";
        char distance[20];
        uint32_t meters = mt_geo_distance_m(
            me->latitude_i, me->longitude_i, n->latitude_i, n->longitude_i, &compass);
        mt_geo_format(distance, sizeof(distance), meters, compass);
        snprintf(line, sizeof(line), "%s of this radio", distance);
        mt_view_node_line(canvas, &y, &room, line);
    }

    // Only what the node has reported: a field it never sent is left out, not shown as 0.
    char a[12];
    uint8_t got = n->metrics;
    line[0] = '\0';
    if(got & MT_METRIC_BATTERY) {
        if(n->battery_level > 100) {
            mt_view_node_append(line, sizeof(line), "powered");
        } else {
            snprintf(a, sizeof(a), "%u%%", n->battery_level);
            mt_view_node_append(line, sizeof(line), a);
        }
    }
    if(got & MT_METRIC_VOLTAGE) {
        mt_text_fixed(a, sizeof(a), n->voltage, 2, false);
        strlcat(a, "V", sizeof(a));
        mt_view_node_append(line, sizeof(line), a);
    }
    if(line[0]) {
        char battery[64];
        snprintf(battery, sizeof(battery), "Battery  %s", line);
        mt_view_node_line(canvas, &y, &room, battery);
    } else {
        mt_view_node_line(canvas, &y, &room, "Battery  --");
    }

    line[0] = '\0';
    if(got & MT_METRIC_TEMPERATURE) {
        mt_text_fixed(a, sizeof(a), n->temperature, 1, false);
        strlcat(a, "C", sizeof(a));
        mt_view_node_append(line, sizeof(line), a);
    }
    if(got & MT_METRIC_HUMIDITY) {
        mt_text_fixed(a, sizeof(a), n->relative_humidity, 0, false);
        strlcat(a, "%", sizeof(a));
        mt_view_node_append(line, sizeof(line), a);
    }
    if(got & MT_METRIC_PRESSURE) {
        mt_text_fixed(a, sizeof(a), n->barometric_pressure, 0, false);
        strlcat(a, "hPa", sizeof(a));
        mt_view_node_append(line, sizeof(line), a);
    }
    if(line[0]) mt_view_node_line(canvas, &y, &room, line);

    line[0] = '\0';
    if(got & MT_METRIC_CH_UTIL) {
        mt_text_fixed(a, sizeof(a), n->channel_utilization, 1, false);
        mt_view_node_append(line, sizeof(line), "Ch util ");
        strlcat(line, a, sizeof(line));
        strlcat(line, "%", sizeof(line));
    }
    if(got & MT_METRIC_AIR_UTIL) {
        mt_text_fixed(a, sizeof(a), n->air_util_tx, 1, false);
        mt_view_node_append(line, sizeof(line), "Air ");
        strlcat(line, a, sizeof(line));
        strlcat(line, "%", sizeof(line));
    }
    if(line[0]) mt_view_node_line(canvas, &y, &room, line);
    mt_model_unlock(m);
}

static bool mt_view_node_input(InputEvent* event, void* context) {
    MtViewNode* v = context;
    bool step = event->type == InputTypeShort || event->type == InputTypeRepeat;

    if(event->type == InputTypeLong && event->key == InputKeyOk) {
        uint32_t to = 0;
        with_view_model(
            v->view,
            MtViewNodeModel * vm,
            {
                mt_model_lock(vm->model);
                if(vm->num != vm->model->my_node_num && vm->model->link == MtLinkReady) {
                    to = vm->num;
                }
                mt_model_unlock(vm->model);
            },
            false);
        if(to && v->trace_cb) v->trace_cb(v->trace_ctx, to);
        return true;
    }
    if(event->type == InputTypeShort && event->key == InputKeyOk) {
        uint32_t to = 0;
        bool mine = false;
        with_view_model(
            v->view,
            MtViewNodeModel * vm,
            {
                mt_model_lock(vm->model);
                mine = vm->num && vm->num == vm->model->my_node_num;
                if(vm->num != vm->model->my_node_num && mt_model_node_find(vm->model, vm->num)) {
                    to = vm->num;
                }
                mt_model_unlock(vm->model);
            },
            false);
        if(to && v->compose_cb) v->compose_cb(v->compose_ctx, to, 0);
        if(mine && v->share_cb) v->share_cb(v->share_ctx);
        return true;
    }
    if(!step || (event->key != InputKeyUp && event->key != InputKeyDown)) return false;

    uint32_t moved_to = 0;
    with_view_model(
        v->view,
        MtViewNodeModel * vm,
        {
            uint8_t order[MT_MAX_NODES];
            mt_model_lock(vm->model);
            uint16_t count = mt_model_sorted(vm->model, order);
            uint16_t at = 0;
            for(uint16_t i = 0; i < count; i++) {
                if(mt_model_node(vm->model, order[i])->num == vm->num) at = i;
            }
            if(count) {
                at = event->key == InputKeyUp ? (at + count - 1) % count : (at + 1) % count;
                vm->num = mt_model_node(vm->model, order[at])->num;
                vm->model->pinned_num = vm->num;
                moved_to = vm->num;
            }
            mt_model_unlock(vm->model);
        },
        true);
    if(moved_to && v->moved_cb) v->moved_cb(v->moved_ctx, moved_to);
    return true;
}

static void mt_view_node_enter(void* context) {
    mt_frame_forget();
    MtViewNode* v = context;
    v->shown = true;
}

static void mt_view_node_exit(void* context) {
    MtViewNode* v = context;
    v->shown = false;
}

MtViewNode* mt_view_node_alloc(MtModel* model) {
    MtViewNode* v = malloc(sizeof(MtViewNode));
    memset(v, 0, sizeof(MtViewNode));
    v->view = view_alloc();
    view_allocate_model(v->view, ViewModelTypeLocking, sizeof(MtViewNodeModel));
    with_view_model(
        v->view,
        MtViewNodeModel * vm,
        {
            vm->model = model;
            vm->num = 0;
        },
        false);
    view_set_context(v->view, v);
    view_set_enter_callback(v->view, mt_view_node_enter);
    view_set_exit_callback(v->view, mt_view_node_exit);
    view_set_draw_callback(v->view, mt_view_node_draw);
    view_set_input_callback(v->view, mt_view_node_input);
    return v;
}

void mt_view_node_free(MtViewNode* v) {
    furi_check(v);
    view_free(v->view);
    free(v);
}

View* mt_view_node_get_view(MtViewNode* v) {
    return v->view;
}

void mt_view_node_set_compose_callback(
    MtViewNode* v,
    MtViewComposeCallback callback,
    void* context) {
    v->compose_cb = callback;
    v->compose_ctx = context;
}

void mt_view_node_set_trace_callback(
    MtViewNode* v,
    MtViewNodeTraceCallback callback,
    void* context) {
    v->trace_cb = callback;
    v->trace_ctx = context;
}

void mt_view_node_set_share_callback(
    MtViewNode* v,
    MtViewNodeShareCallback callback,
    void* context) {
    v->share_cb = callback;
    v->share_ctx = context;
}

void mt_view_node_set_moved_callback(
    MtViewNode* v,
    MtViewNodeMovedCallback callback,
    void* context) {
    v->moved_cb = callback;
    v->moved_ctx = context;
}

void mt_view_node_set_node(MtViewNode* v, uint32_t node_num) {
    with_view_model(
        v->view,
        MtViewNodeModel * vm,
        {
            vm->num = node_num;
            mt_model_lock(vm->model);
            vm->model->pinned_num = node_num;
            mt_model_unlock(vm->model);
        },
        true);
}

void mt_view_node_update(MtViewNode* v) {
    // (A commit of a screen that is not on it still redraws the one that is.)
    if(!v->shown) return;
    MT_VIEW_UPDATE_IF_CHANGED(v->view, v->sig, v->drawn_tick, MtViewNodeModel, mt_sig_lists(m));
}
