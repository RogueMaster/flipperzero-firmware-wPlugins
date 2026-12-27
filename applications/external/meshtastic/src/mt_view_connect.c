// SPDX-License-Identifier: GPL-3.0-only
#include "mt_text.h"
#include "mt_view_text.h"
#include "mt_view_connect.h"
#include "mt_prof.h"
#include "mt_view_sig.h"
#include "mt_view_frame.h"
#include "mt_view_chirpy.h"
#include "mt_view_header.h"
#include "mt_icons.h"

#include <gui/elements.h>

struct MtViewConnect {
    View* view;
    volatile bool shown; // between its enter and its exit: updates are for nothing else
    MtViewPageCallback page_cb;
    void* page_ctx;
    MtViewConnectOkCallback ok_cb; // the menu
    MtViewConnectOkCallback read_cb; // the new messages
    void* ok_ctx;
    uint32_t sig; // what was on the screen at the last redraw
    uint32_t drawn_tick; // and when
};

typedef struct {
    MtModel* model;
    uint32_t poll_tick; // when the lights last looked
    uint32_t tx_seen; // what they saw then: the last frame to the radio (a tick)
    uint32_t rx_seen; // and the count of frames from it
    uint32_t tx_flash; // when each light last flashed
    uint32_t rx_flash;
} MtViewConnectModel;

// The modem lights work as the iOS app's do: once a second it looks whether frames went to
// or came from the radio, and a light that saw some flashes for the length of its fade.
#define MT_CONNECT_LIGHT_POLL_MS 1000
#define MT_CONNECT_LIGHT_MS      300

// A light: lit, a filled dot; out, a ring.
static void mt_view_connect_light(Canvas* canvas, int32_t x, int32_t y, bool lit) {
    if(lit) {
        canvas_draw_disc(canvas, x, y, 3);
    } else {
        canvas_draw_circle(canvas, x, y, 3);
    }
}

// The small Chirpy, on the right above the last line (which has the whole width), his
// antenna up through the header's line. He is drawn after the header and only in black: a
// long name keeps its width, and his antenna runs over its end.
#define MT_CONNECT_CHIRPY_W      34
#define MT_CONNECT_CHIRPY_H      46
#define MT_CONNECT_CHIRPY_BOTTOM 53 // his feet: two rows of air above the last line
#define MT_CONNECT_CHIRPY_X      (127 - MT_CONNECT_CHIRPY_W)
#define MT_CONNECT_TEXT_W        (MT_CONNECT_CHIRPY_X - 3)

// Chirpy, small: a slow bob, a hop while a light is lit, still when he is asleep; a "z"
// beside him then.
static void mt_view_connect_chirpy(Canvas* canvas, bool busy) {
    uint32_t frame = furi_get_tick() / MT_CHIRPY_FRAME_MS;
    bool asleep = mt_chirpy_mood == MtChirpyAsleep;
    int32_t dy = 0;
    if(busy && !asleep) {
        dy = (frame % 2) ? -2 : 0;
    } else if(!asleep && mt_chirpy_mood != MtChirpySulking) {
        dy = (frame / 4) % 2 ? -1 : 0;
    }
    // Only his black pixels: the header's line and a long name stay whole where he reaches
    // up into them.
    canvas_set_bitmap_mode(canvas, true);
    canvas_draw_icon(
        canvas,
        MT_CONNECT_CHIRPY_X,
        MT_CONNECT_CHIRPY_BOTTOM + 1 - MT_CONNECT_CHIRPY_H + dy,
        mt_icon_chirpy_small);
    canvas_set_bitmap_mode(canvas, false);
    if(asleep) {
        uint32_t step = (frame / 2) % 4;
        canvas_draw_str(canvas, MT_CONNECT_CHIRPY_X - 6, 30 - (int32_t)step, "z");
    }
}

#define MT_CONNECT_EMOJI_W   14 // the short name's emoji, and air after it
#define MT_CONNECT_BATTERY_W 20 // the outline; the nub is two more
#define MT_CONNECT_BATTERY_H 8

// A battery at x, y (its top left): rounded outline, nub on the right, filled to `percent`.
// Powered: full, with a lightning bolt cut out of the middle.
static void
    mt_view_connect_battery(Canvas* canvas, int32_t x, int32_t y, uint8_t percent, bool powered) {
    const int32_t w = MT_CONNECT_BATTERY_W, h = MT_CONNECT_BATTERY_H;
    canvas_draw_rframe(canvas, x, y, w, h, 2);
    canvas_draw_box(canvas, x + w, y + 2, 2, h - 4); // the nub
    if(percent > 100) percent = 100;
    // inside, a pixel of air all round: w - 4 wide at most
    int32_t fill = (int32_t)((w - 4) * percent + 50) / 100;
    if(percent && !fill) fill = 1; // a sliver, not nothing, while there is any charge
    if(fill) canvas_draw_box(canvas, x + 2, y + 2, fill, h - 4);
    if(powered) {
        // a bolt, cleared out of the full bar
        static const int8_t bolt[][2] = {{1, 0}, {0, 1}, {1, 1}, {2, 1}, {1, 2}, {0, 3}};
        canvas_set_color(canvas, ColorWhite);
        int32_t bx = x + w / 2 - 1, by = y + 2;
        for(size_t i = 0; i < sizeof(bolt) / sizeof(bolt[0]); i++) {
            canvas_draw_dot(canvas, bx + bolt[i][0], by + bolt[i][1]);
        }
        canvas_set_color(canvas, ColorBlack);
    }
}

static void mt_view_connect_draw_body(Canvas* canvas, void* _model);
static uint32_t mt_view_connect_sig(MtViewConnectModel* vm, MtModel* m, uint32_t now);
static void mt_view_connect_draw(Canvas* canvas, void* _model) {
    uint32_t t0 = mt_prof_start();
    MtViewConnectModel* vm = _model;
    mt_model_lock(vm->model);
    uint32_t key = mt_view_connect_sig(vm, vm->model, furi_get_tick());
    mt_model_unlock(vm->model);
    if(!mt_frame_reuse(canvas, MtFrameConnect, key)) {
        mt_view_connect_draw_body(canvas, _model);
        mt_frame_keep(canvas, MtFrameConnect, key);
    }
    mt_prof_end(MtProfDrawConnect, t0);
}

static void mt_view_connect_draw_body(Canvas* canvas, void* _model) {
    MtViewConnectModel* vm = _model;
    MtModel* m = vm->model;
    char line[40];

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    uint32_t t_lock = mt_prof_start();
    mt_model_lock(m);
    mt_prof_end(MtProfDrawLockWait, t_lock);
    MtLinkState link = m->link;
    MtNode* me = mt_model_my_node(m);

    // Header: the radio's name once synced, otherwise the link state. (Its short name is not
    // here: an emoji one is on the first line, a text code on the radio's page.)
    if(link == MtLinkNoRadio) {
        mt_view_header_draw(canvas, "No radio", NULL);
    } else if(link == MtLinkSyncing) {
        // The count takes the short name's place on the right, so it never runs off.
        snprintf(line, sizeof(line), "%u", m->nodes_received);
        mt_view_header_draw(canvas, "Syncing...", line);
    } else {
        // The long name has the whole width; the short name is on the radio's page.
        mt_view_header_draw_title_first(canvas, me ? me->long_name : "Connected", NULL);
    }
    if(link == MtLinkNoRadio) {
        // Tell the two common faults apart: nothing arriving vs. bytes that never form a frame.
        // Chirpy waits beside the text, so the lines are short.
        static const char* const nothing[] = {
            "Nothing received.", "Check wiring:", "radio TX to pin 14,", "RX to pin 13."};
        char baud_line[24];
        snprintf(baud_line, sizeof(baud_line), "baud (%lu).", m->baud);
        const char* const garbage[] = {
            "Bytes, no frames.", "Check serial.mode", "PROTO and the", baud_line};
        const char* const* hint = m->rx_bytes == 0 ? nothing : garbage;
        for(uint8_t i = 0; i < 4; i++) {
            canvas_draw_str(canvas, 0, 22 + i * 9, hint[i]);
        }
        snprintf(
            line,
            sizeof(line),
            "rx %lu  noise %lu  fr %lu",
            m->rx_bytes,
            m->noise_bytes,
            m->frames);
        for(size_t len = strlen(line);
            len && canvas_string_width(canvas, line) > MT_CHIRPY_TEXT_WIDTH;) {
            line[--len] = '\0';
        }
        canvas_draw_str(canvas, 0, 63, line);
        mt_model_unlock(m);
        mt_view_chirpy_draw(canvas, MT_CHIRPY_X, false);
        return;
    }

    if(link == MtLinkSyncing && !m->synced_once) {
        // The first sync: nothing to show yet but that it is coming. Later syncs (the node
        // list is refreshed now and then) keep the stats on the screen.
        uint16_t nodes = m->nodes_received;
        mt_model_unlock(m);
        canvas_draw_str(canvas, 0, 25, "Talking to the radio.");
        if(nodes) {
            snprintf(line, sizeof(line), "%u node%s so far...", nodes, nodes == 1 ? "" : "s");
            canvas_draw_str(canvas, 0, 37, line);
        } else {
            canvas_draw_str(canvas, 0, 37, "Reading its settings...");
        }
        mt_view_chirpy_draw(canvas, MT_CHIRPY_X, true);
        return;
    }

    // Chirpy, small, has the bottom right corner; the text keeps to the left of him.
    int y = 24;
    // The first line: this radio's short name when it is an emoji (a text code is left to
    // its page), the battery as a phone shows it (an outline with a nub, filled as far as it
    // is charged, a bolt when on power), then the nodes online.
    int32_t x = 0;
    uint16_t emoji;
    const char* short_drawn = me ? mt_model_node_short(m, me) : "";
    if(mt_text_emoji_at(short_drawn, &emoji)) {
        mt_view_text_draw(
            canvas, 0, y - MT_VIEW_TEXT_EMOJI_BASE, MT_VIEW_TEXT_EMOJI_ROW_H, short_drawn, 2);
        x = MT_CONNECT_EMOJI_W;
    }
    bool known = me && (me->metrics & MT_METRIC_BATTERY);
    bool powered = known && me->battery_level > 100;
    mt_view_connect_battery(
        canvas,
        x,
        y - MT_CONNECT_BATTERY_H + 1,
        known ? (powered ? 100 : me->battery_level) : 0,
        powered);
    x += MT_CONNECT_BATTERY_W + 4; // its nub, and air
    if(m->local.valid) {
        snprintf(
            line,
            sizeof(line),
            "Online %u/%u",
            m->local.num_online_nodes,
            m->local.num_total_nodes);
    } else {
        snprintf(line, sizeof(line), "Online -/%u", m->node_count);
    }
    // Beside Chirpy's hand there is room for "41/41" when the word does not fit too.
    const char* nodes = line;
    if(x + canvas_string_width(canvas, line) > MT_CONNECT_TEXT_W) nodes = line + 7;
    canvas_draw_str(canvas, x, y, nodes);
    y += 12;

    // The second line: the channel's use and this radio's airtime.
    float ch = m->local.valid ? m->local.channel_utilization : (me ? me->channel_utilization : 0);
    float air = m->local.valid ? m->local.air_util_tx : (me ? me->air_util_tx : 0);
    char ch_text[12], air_text[12];
    mt_text_fixed(ch_text, sizeof(ch_text), ch, 1, false);
    mt_text_fixed(air_text, sizeof(air_text), air, 1, false);
    snprintf(line, sizeof(line), "Ch %s%% Air %s%%", ch_text, air_text);
    for(size_t len = strlen(line); len && canvas_string_width(canvas, line) > MT_CONNECT_TEXT_W;) {
        line[--len] = '\0';
    }
    canvas_draw_str(canvas, 0, y, line);
    y += 12;

    // The third line: two modem lights, in the iOS app's order: TX blinks when a frame goes
    // to the radio, RX when one comes from it.
    uint32_t now = furi_get_tick();
    uint32_t lit_for = furi_ms_to_ticks(MT_CONNECT_LIGHT_MS);
    bool tx_lit = vm->tx_flash && now - vm->tx_flash < lit_for;
    bool rx_lit = vm->rx_flash && now - vm->rx_flash < lit_for;
    canvas_draw_str(canvas, 0, y, "TX");
    mt_view_connect_light(canvas, 17, y - 4, tx_lit);
    canvas_draw_str(canvas, 28, y, "RX");
    mt_view_connect_light(canvas, 46, y - 4, rx_lit);
    y = 63;

    // The last line, the whole width: the new messages (OK reads them), or none (OK opens
    // the menu).
    uint16_t unread = mt_model_unread(m);
    if(unread) {
        snprintf(line, sizeof(line), "%u%s new", unread, unread >= MT_MAX_MESSAGES ? "+" : "");
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str(canvas, 0, y, line);
        canvas_set_font(canvas, FontSecondary);
        // "OK: read", then a down arrow and "menu": Down opens the menu (and its settings).
        canvas_draw_str_aligned(canvas, 127, y, AlignRight, AlignBottom, "menu");
        int32_t ax = 127 - canvas_string_width(canvas, "menu") - 7;
        for(int32_t i = 0; i < 3; i++) {
            canvas_draw_line(canvas, ax + i, y - 5 + i, ax + 4 - i, y - 5 + i);
        }
        canvas_draw_str_aligned(canvas, ax - 5, y, AlignRight, AlignBottom, "OK: read");
    } else {
        canvas_draw_str(canvas, 0, y, "No new messages");
        canvas_draw_str_aligned(canvas, 127, y, AlignRight, AlignBottom, "OK: menu");
    }
    mt_model_unlock(m);
    mt_view_connect_chirpy(canvas, tx_lit || rx_lit);
}

static bool mt_view_connect_input(InputEvent* event, void* context) {
    MtViewConnect* v = context;
    // OK: the new messages when there are any, else the menu. Down, or OK held: the menu
    // always, so its settings are a key away even with messages waiting.
    if((event->key == InputKeyOk && event->type == InputTypeLong) ||
       (event->key == InputKeyDown && event->type == InputTypeShort)) {
        if(v->ok_cb) v->ok_cb(v->ok_ctx);
        return true;
    }
    if(event->type != InputTypeShort || !v->page_cb) return false;
    if(event->key == InputKeyOk) {
        uint16_t unread = 0;
        with_view_model(
            v->view,
            MtViewConnectModel * vm,
            {
                mt_model_lock(vm->model);
                unread = mt_model_unread(vm->model);
                mt_model_unlock(vm->model);
            },
            false);
        if(unread && v->read_cb) {
            v->read_cb(v->ok_ctx);
        } else if(v->ok_cb) {
            v->ok_cb(v->ok_ctx);
        }
        return true;
    }
    if(event->key == InputKeyRight) {
        v->page_cb(v->page_ctx, 1);
        return true;
    }
    if(event->key == InputKeyLeft) {
        v->page_cb(v->page_ctx, -1);
        return true;
    }
    return false;
}

static void mt_view_connect_enter(void* context) {
    mt_frame_forget();
    MtViewConnect* v = context;
    v->shown = true;
}

static void mt_view_connect_exit(void* context) {
    MtViewConnect* v = context;
    v->shown = false;
}

MtViewConnect* mt_view_connect_alloc(MtModel* model) {
    MtViewConnect* v = malloc(sizeof(MtViewConnect));
    memset(v, 0, sizeof(MtViewConnect));
    v->page_cb = NULL;
    v->page_ctx = NULL;
    v->view = view_alloc();
    view_allocate_model(v->view, ViewModelTypeLockFree, sizeof(MtViewConnectModel));
    with_view_model(v->view, MtViewConnectModel * vm, { vm->model = model; }, false);
    view_set_context(v->view, v);
    view_set_enter_callback(v->view, mt_view_connect_enter);
    view_set_exit_callback(v->view, mt_view_connect_exit);
    view_set_draw_callback(v->view, mt_view_connect_draw);
    view_set_input_callback(v->view, mt_view_connect_input);
    return v;
}

void mt_view_connect_set_read_callback(MtViewConnect* v, MtViewConnectOkCallback callback) {
    v->read_cb = callback;
}

void mt_view_connect_set_ok_callback(
    MtViewConnect* v,
    MtViewConnectOkCallback callback,
    void* context) {
    v->ok_cb = callback;
    v->ok_ctx = context;
}

void mt_view_connect_set_page_callback(
    MtViewConnect* v,
    MtViewPageCallback callback,
    void* context) {
    v->page_cb = callback;
    v->page_ctx = context;
}

void mt_view_connect_free(MtViewConnect* v) {
    furi_check(v);
    view_free(v->view);
    free(v);
}

View* mt_view_connect_get_view(MtViewConnect* v) {
    return v->view;
}

// Lock held. The lights look at the traffic once a second and flash for a moment.
static void mt_view_connect_poll(MtViewConnectModel* vm, MtModel* m, uint32_t now) {
    if(now - vm->poll_tick >= furi_ms_to_ticks(MT_CONNECT_LIGHT_POLL_MS)) {
        if(vm->poll_tick && m->to_radio_tick != vm->tx_seen) vm->tx_flash = now;
        if(vm->poll_tick && m->frames != vm->rx_seen) vm->rx_flash = now;
        vm->tx_seen = m->to_radio_tick;
        vm->rx_seen = m->frames;
        vm->poll_tick = now;
    }
}

// Lock held. Everything the screen shows, and nothing else.
static uint32_t mt_view_connect_sig(MtViewConnectModel* vm, MtModel* m, uint32_t now) {
    uint32_t h = MT_SIG_START;
    MtNode* me = mt_model_my_node(m);
    h = mt_sig(h, (uint32_t)m->link);
    h = mt_sig(h, m->synced_once);
    if(me) {
        h = mt_sig_str(h, me->short_name);
        h = mt_sig_str(h, me->long_name);
        h = mt_sig(h, me->metrics & MT_METRIC_BATTERY);
        h = mt_sig(h, me->battery_level);
        h = mt_sig(h, (uint32_t)(me->channel_utilization * 10));
        h = mt_sig(h, (uint32_t)(me->air_util_tx * 10));
    }
    if(m->link == MtLinkNoRadio) {
        h = mt_sig(h, m->rx_bytes);
        h = mt_sig(h, m->noise_bytes);
        h = mt_sig(h, m->frames);
        h = mt_sig(h, m->baud);
    }
    h = mt_sig(h, furi_get_tick() / MT_CHIRPY_FRAME_MS); // Chirpy is always on
    h = mt_sig(h, m->nodes_received);
    h = mt_sig(h, m->local.valid);
    h = mt_sig(h, m->local.num_online_nodes);
    h = mt_sig(h, m->local.num_total_nodes);
    h = mt_sig(h, (uint32_t)(m->local.channel_utilization * 10));
    h = mt_sig(h, (uint32_t)(m->local.air_util_tx * 10));
    h = mt_sig(h, m->node_count);
    h = mt_sig(h, mt_model_unread(m));
    uint32_t lit_for = furi_ms_to_ticks(MT_CONNECT_LIGHT_MS);
    h = mt_sig(h, vm->tx_flash && now - vm->tx_flash < lit_for);
    h = mt_sig(h, vm->rx_flash && now - vm->rx_flash < lit_for);
    return h;
}

void mt_view_connect_update(MtViewConnect* v) {
    // (A commit of a screen that is not on it still redraws the one that is.)
    if(!v->shown) return;
    bool changed = false;
    with_view_model(
        v->view,
        MtViewConnectModel * vm,
        {
            uint32_t now = furi_get_tick();
            mt_model_lock(vm->model);
            mt_view_connect_poll(vm, vm->model, now);
            uint32_t h = mt_view_connect_sig(vm, vm->model, now);
            mt_model_unlock(vm->model);
            changed = mt_sig_due(h, &v->sig, &v->drawn_tick);
        },
        false);
    if(changed) {
        mt_prof_end(MtProfConnectCommit, mt_prof_start());
        with_view_model(v->view, MtViewConnectModel * vm, { UNUSED(vm); }, true);
    }
}
