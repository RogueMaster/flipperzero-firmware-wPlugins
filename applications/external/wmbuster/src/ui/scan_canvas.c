/*
 * Custom scan list — see scan_canvas.h for the contract.
 *
 * Layout of the 128x64 monochrome screen:
 *
 *   y = 0..10   header bar:   "868.95 T+C INT  [antenna] 15 [packet] 154"
 *   y = 12..51  list area:    4 rows × 10 px
 *   y = 52..63  footer:       [< Config]  [Brand >] / [Type >]
 *
 * The header counts the meters in the list, after the antenna mark, and the
 * telegrams, after the packet mark. When both don't fit beside the label, the frequency goes.
 *
 * Every row has the same columns, at the same place whatever they hold:
 *   signal bars | pin | type or manufacturer | ID | lock |   value
 * The pin column (a 3x6 mark at x = 14) exists only while some row in the
 * list is pinned. A meter restored
 * from meters.csv and not heard yet this session shows a clock mark in
 * place of its signal bars, so a weak meter heard again (baseline dots)
 * never looks like one that is still waiting.
 *
 * The currently selected row is rendered inverted (filled rectangle with
 * white-on-black text) so the cursor is unmistakable even when many rows
 * are visible. Up/Down move the cursor and wrap around at the ends (a held
 * key stops there), OK fires the tap callback with the original meter
 * index, Left and Right fire the footer callback, Back leaves the view
 * (handled by the scene manager via the standard navigation callback).
 */

#include "scan_canvas.h"
#include "scan_scroll.h"
#include "../app/wmbus_app_i.h"

#include <gui/canvas.h>
#include <gui/elements.h>
#include <input/input.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define SCAN_VISIBLE_ROWS 4
#define SCAN_ROW_HEIGHT   10
#define SCAN_HEADER_H     11
#define SCAN_FOOTER_H     12 /* elements_button_* */
#define SCAN_LIST_TOP     (SCAN_HEADER_H + 1)
#define SCAN_LIST_BOTTOM  (64 - SCAN_FOOTER_H)

typedef struct {
    ScanRow rows[WMBUS_MAX_METERS];
    size_t row_count;
    size_t cursor; /* selected row in `rows[]`               */
    size_t scroll; /* index of the topmost visible row       */
    char band[20];
    bool show_brand; /* name column: manufacturer, not type      */
    const char* empty_text; /* shown when there are no rows           */
    uint32_t total_telegrams;
} ScanModel;

/* What the view holds: the model itself is lent by the caller, NULL while the
 * other screen has it. Code in with_model is skipped then. */
typedef struct {
    ScanModel* m;
} ScanModelRef;

#define with_model(sc, code, update) \
    with_view_model(                 \
        (sc)->view,                  \
        ScanModelRef* ref,           \
        {                            \
            ScanModel* m = ref->m;   \
            if(m) code               \
        },                           \
        update)

struct ScanCanvas {
    View* view;
    ScanCanvasTapCb cb;
    void* cb_ctx;
    ScanCanvasButtonCb button_cb;
    void* button_ctx;
};

/* ---------- Drawing helpers ---------- */

/* Draws a 4-bar signal indicator. Caller is responsible for the canvas
 * pen colour BEFORE and AFTER the call — we never reset it, so the rest
 * of the row continues painting in the same colour (matters for the
 * inverted/selected row). */
static void draw_signal_bars(Canvas* c, int x, int y, int8_t rssi) {
    int level = 0;
    if(rssi >= -55)
        level = 4;
    else if(rssi >= -65)
        level = 3;
    else if(rssi >= -75)
        level = 2;
    else if(rssi >= -85)
        level = 1;
    for(int i = 0; i < 4; i++) {
        int h = (i + 1) * 2;
        int bx = x + i * 3;
        int by = y - h;
        if(i >= level)
            canvas_draw_dot(c, bx, y - 1);
        else
            canvas_draw_box(c, bx, by, 2, h);
    }
}

/* Clock mark for a meter restored from meters.csv and not heard this
 * session: a 7x7 dial with two hands in the bars' column, bottom at `y`,
 * in the current pen colour (so it inverts with the selected row). Its
 * saved level is stale, so the list doesn't show it; the detail screen
 * does. */
static void draw_restored_mark(Canvas* c, int x, int y) {
    int cx = x + 5, cy = y - 4;
    canvas_draw_circle(c, cx, cy, 3);
    canvas_draw_line(c, cx, cy, cx, cy - 2);
    canvas_draw_line(c, cx, cy, cx + 1, cy);
}

/* Marks for the header: a 7x7 antenna mast with waves for the meters and a
 * solid 7x5 envelope with a dark flap for the packets. An outline of that
 * size is not recognisable. */
#define ANTENNA_MARK_W 7
static const uint8_t k_antenna_mark[] = {0x22, 0x49, 0x5D, 0x49, 0x2A, 0x08, 0x1C};
#define PACKET_MARK_W 7
static const uint8_t k_packet_mark[] = {0x3E, 0x5D, 0x6B, 0x77, 0x7F};

/* Kept small: with 32 meters and the screen shown over USB a few hundred
 * bytes more of code reboot the Flipper. */
static void draw_header(Canvas* c, const ScanModel* m) {
    canvas_set_font(c, FontSecondary);
    canvas_draw_box(c, 0, 0, 128, SCAN_HEADER_H);
    canvas_set_color(c, ColorWhite);

    /* The counts, right to left. Five digits would run into a filter's
     * label, so thousands from there on. */
    char num[12];
    uint32_t n = m->total_telegrams;
    snprintf(
        num, sizeof(num), n < 10000 ? "%lu" : "%luk", (unsigned long)(n < 10000 ? n : n / 1000));
    int digits = (int)strlen(num);
    int x = 126 - (int)canvas_string_width(c, num);
    canvas_draw_str(c, x, 8, num);
    x -= 2 + PACKET_MARK_W;
    canvas_draw_xbm(c, x, 2, PACKET_MARK_W, sizeof(k_packet_mark), k_packet_mark);
    snprintf(num, sizeof(num), "%lu", (unsigned long)m->row_count);
    digits += (int)strlen(num);
    x -= 3 + (int)canvas_string_width(c, num);
    canvas_draw_str(c, x, 8, num);
    canvas_draw_xbm(
        c, x - 2 - ANTENNA_MARK_W, 1, ANTENNA_MARK_W, sizeof(k_antenna_mark), k_antenna_mark);

    /* The label gets what the counts leave; its frequency goes when short of
     * room. 19 are the marks and gaps, less the empty column after each
     * number. All digits count as 6 wide: "1" is 3, and with the real width
     * the frequency would come and go while the count goes up. */
    const char* label = m->band;
    if(label[0] == '8' && 2 + (int)canvas_string_width(c, label) + 1 > 126 - 19 - 6 * digits)
        label = strchr(label, ' ') + 1;
    canvas_draw_str(c, 2, 8, label);
    canvas_set_color(c, ColorBlack);
}

static void draw_footer(Canvas* c, const ScanModel* m) {
    canvas_set_font(c, FontSecondary);
    elements_button_left(c, "Config");
    if(m->row_count) elements_button_right(c, m->show_brand ? "Type" : "Brand");
}

static void fit_scan_text(Canvas* c, char* s, int max_w) {
    while(canvas_string_width(c, s) > max_w && s[0]) {
        s[strlen(s) - 1] = 0;
    }
}

static int right_edge_for(bool has_scrollbar) {
    return has_scrollbar ? 122 : 126;
}

#define SCAN_TEXT_X     14
#define SCAN_PIN_X      SCAN_TEXT_X
#define SCAN_TEXT_X_PIN (SCAN_TEXT_X + 5)
/* Columns after the name's x: the ID and the lock. The name is at most 4
 * letters wide ("HotW"), the ID 4 hex digits. */
#define SCAN_ID_DX      27
#define SCAN_LOCK_DX    52
#define SCAN_LOCK_W     5
#define SCAN_VALUE_GAP  2

/* The name's x: shifted right to make room for the pin mark when any row
 * is pinned, so the columns stay aligned across rows. */
static int scan_text_x(const ScanModel* m) {
    for(size_t i = 0; i < m->row_count; i++)
        if(m->rows[i].pinned) return SCAN_TEXT_X_PIN;
    return SCAN_TEXT_X;
}

/* Pin mark: a 3x3 head on a 1-px stem, bottom at `y`, in the current pen
 * colour (so it inverts with the selected row). */
static void draw_pin(Canvas* c, int x, int y) {
    canvas_draw_box(c, x, y - 6, 3, 3);
    canvas_draw_line(c, x + 1, y - 3, x + 1, y - 1);
}

/* Lock mark, 5x7, bottom at `y`, in the current pen colour: closed without
 * a key, open once decrypted. A key that does not fit shows "!". */
static void draw_lock(Canvas* c, int x, int y, MeterLock lock) {
    if(lock == MeterLockNone) return;
    if(lock == MeterLockBad) {
        canvas_draw_box(c, x + 2, y - 7, 2, 4);
        canvas_draw_box(c, x + 2, y - 2, 2, 2);
        return;
    }
    canvas_draw_box(c, x, y - 4, 5, 4);
    canvas_draw_line(c, x + 1, y - 7, x + 3, y - 7);
    canvas_draw_line(c, x + 1, y - 7, x + 1, y - 5);
    if(lock == MeterLockClosed) canvas_draw_line(c, x + 3, y - 7, x + 3, y - 5);
}

static void
    draw_row(Canvas* c, int y_top, const ScanRow* r, bool selected, bool has_scrollbar, int text_x) {
    /* Selected rows paint inverted; the pen colour must remain set across
     * every draw call in the row. */
    if(selected) {
        canvas_set_color(c, ColorBlack);
        canvas_draw_box(c, 0, y_top, 128, SCAN_ROW_HEIGHT);
        canvas_set_color(c, ColorWhite); /* paint everything else white */
    } else {
        canvas_set_color(c, ColorBlack);
    }

    if(r->restored)
        draw_restored_mark(c, 1, y_top + SCAN_ROW_HEIGHT - 1);
    else
        draw_signal_bars(c, 1, y_top + SCAN_ROW_HEIGHT - 1, r->rssi);

    canvas_set_font(c, FontSecondary);
    int text_y = y_top + SCAN_ROW_HEIGHT - 2;

    if(r->pinned) draw_pin(c, SCAN_PIN_X, text_y);
    canvas_draw_str(c, text_x, text_y, r->name);
    canvas_draw_str(c, text_x + SCAN_ID_DX, text_y, r->id);
    draw_lock(c, text_x + SCAN_LOCK_DX, text_y, (MeterLock)r->lock);

    /* The caller fills `value` with the short reading or ENC / BAD. A rare
     * long one is cut instead of moving the columns. */
    char val[sizeof(r->value)];
    snprintf(val, sizeof(val), "%s", r->value);
    int right_edge = right_edge_for(has_scrollbar);
    fit_scan_text(c, val, right_edge - (text_x + SCAN_LOCK_DX + SCAN_LOCK_W + SCAN_VALUE_GAP));
    if(val[0]) canvas_draw_str(c, right_edge - (int)canvas_string_width(c, val), text_y, val);

    canvas_set_color(c, ColorBlack);
}

/* ---------- View callbacks ---------- */

static void scan_view_draw(Canvas* c, void* m_) {
    const ScanModel* m = ((const ScanModelRef*)m_)->m;
    canvas_clear(c);
    if(!m) return;
    draw_header(c, m);

    if(m->row_count == 0) {
        canvas_set_font(c, FontPrimary);
        canvas_draw_str_aligned(
            c, 64, 32, AlignCenter, AlignCenter, m->empty_text ? m->empty_text : "");
        draw_footer(c, m);
        return;
    }

    bool has_scrollbar = m->row_count > SCAN_VISIBLE_ROWS;
    int text_x = scan_text_x(m);

    /* Visible window: rows[scroll .. scroll+SCAN_VISIBLE_ROWS-1]. */
    for(size_t i = 0; i < SCAN_VISIBLE_ROWS; i++) {
        size_t idx = m->scroll + i;
        if(idx >= m->row_count) break;
        int y = SCAN_LIST_TOP + (int)i * SCAN_ROW_HEIGHT;
        draw_row(c, y, &m->rows[idx], idx == m->cursor, has_scrollbar, text_x);
    }

    /* Scrollbar — thin column on the right edge of the list area. */
    if(has_scrollbar) {
        elements_scrollbar_pos(
            c, 127, SCAN_LIST_TOP, SCAN_LIST_BOTTOM - SCAN_LIST_TOP, m->cursor, m->row_count);
    }

    draw_footer(c, m);
}

static void keep_cursor_visible(ScanModel* m) {
    m->scroll = scan_scroll_fit(m->scroll, m->cursor, m->row_count, SCAN_VISIBLE_ROWS);
}

static bool scan_view_input(InputEvent* ev, void* ctx) {
    ScanCanvas* sc = ctx;
    if(ev->type != InputTypeShort && ev->type != InputTypeRepeat) return false;
    bool handled = false;
    bool need_redraw = false;

    if(ev->key == InputKeyUp || ev->key == InputKeyDown) {
        with_model(
            sc,
            {
                if(m->row_count == 0) {
                    /* nothing */
                } else {
                    /* A press at either end wraps around; a held key stops
                     * there, or it would race past the row looked for. */
                    bool wrap = ev->type == InputTypeShort;
                    size_t last = m->row_count - 1;
                    if(ev->key == InputKeyUp) {
                        if(m->cursor > 0)
                            m->cursor--;
                        else if(wrap)
                            m->cursor = last;
                    } else {
                        if(m->cursor < last)
                            m->cursor++;
                        else if(wrap)
                            m->cursor = 0;
                    }
                    keep_cursor_visible(m);
                    need_redraw = true;
                }
            },
            need_redraw);
        handled = true;
    } else if(ev->key == InputKeyOk && ev->type == InputTypeShort) {
        uint16_t mi = 0xFFFF;
        with_model(
            sc,
            {
                if(m->cursor < m->row_count) mi = m->rows[m->cursor].meter_idx;
            },
            false);
        if(mi != 0xFFFF && sc->cb) sc->cb(sc->cb_ctx, mi);
        handled = true;
    } else if(ev->key == InputKeyLeft || ev->key == InputKeyRight) {
        if(ev->type == InputTypeShort && sc->button_cb)
            sc->button_cb(
                sc->button_ctx, ev->key == InputKeyLeft ? ScanButtonConfig : ScanButtonName);
        handled = true;
    }
    return handled;
}

/* ---------- Public API ---------- */

ScanCanvas* scan_canvas_alloc(void) {
    ScanCanvas* sc = malloc(sizeof(ScanCanvas));
    memset(sc, 0, sizeof(*sc));
    sc->view = view_alloc();
    view_allocate_model(sc->view, ViewModelTypeLocking, sizeof(ScanModelRef));
    view_set_context(sc->view, sc);
    view_set_draw_callback(sc->view, scan_view_draw);
    view_set_input_callback(sc->view, scan_view_input);
    return sc;
}

void scan_canvas_free(ScanCanvas* sc) {
    if(!sc) return;
    view_free(sc->view);
    free(sc);
}

/* On top of the two sizes: the View, its model's mutex and the block
 * headers. */
size_t scan_canvas_heap(void) {
    return sizeof(ScanCanvas) + sizeof(ScanModelRef) + 232;
}

size_t scan_canvas_model_size(void) {
    return sizeof(ScanModel);
}

void scan_canvas_set_model(ScanCanvas* sc, void* model) {
    with_view_model(
        sc->view,
        ScanModelRef * ref,
        {
            if(model) memset(model, 0, sizeof(ScanModel));
            ref->m = model;
        },
        false);
}

View* scan_canvas_get_view(ScanCanvas* sc) {
    return sc->view;
}

ScanPosition scan_canvas_get_position(ScanCanvas* sc) {
    ScanPosition pos = {0};
    with_model(
        sc,
        {
            pos.cursor = m->cursor;
            pos.scroll = m->scroll;
        },
        false);
    return pos;
}

void scan_canvas_set_position(ScanCanvas* sc, ScanPosition pos) {
    with_model(
        sc,
        {
            m->cursor = pos.cursor;
            m->scroll = pos.scroll;
        },
        false);
}

void scan_canvas_set_tap_callback(ScanCanvas* sc, ScanCanvasTapCb cb, void* ctx) {
    sc->cb = cb;
    sc->cb_ctx = ctx;
}

void scan_canvas_set_button_callback(ScanCanvas* sc, ScanCanvasButtonCb cb, void* ctx) {
    sc->button_cb = cb;
    sc->button_ctx = ctx;
}

void scan_canvas_fill_rows(ScanCanvas* sc, ScanCanvasFillCb fill, void* ctx) {
    with_model(
        sc,
        {
            size_t n = fill(m->rows, ctx);
            m->row_count = n;
            if(m->cursor >= n) m->cursor = n ? n - 1 : 0;
            keep_cursor_visible(m);
        },
        true);
}

void scan_canvas_set_meta(
    ScanCanvas* sc,
    const char* band,
    bool show_brand,
    uint32_t total_telegrams,
    const char* empty_text) {
    with_model(
        sc,
        {
            strncpy(m->band, band, sizeof(m->band) - 1);
            m->band[sizeof(m->band) - 1] = 0;
            m->show_brand = show_brand;
            m->total_telegrams = total_telegrams;
            m->empty_text = empty_text;
        },
        true);
}
