/* Copyright (c) 2026 banquii. SPDX-License-Identifier: GPL-3.0-only */
#include "ui_start.h"

#include <furi.h>
#include <gui/canvas.h>
#include <gui/elements.h>
#include <storage/storage.h>

/* ---------------- splash ---------------- */

/* The opening splash: a dolphin races a
 * podracer across the desert with his goggles raised, turns to you with a grin and says "Now this is
 * pod racing!", then exits right past a fixed camera while a diagonal wipe reveals the CommTech
 * Reader title in his wake and the credit "by banquii". 72 steps played once at POD_FPS (9 s), then
 * the start screen; any key but Back skips, Back leaves the app. All text is in the pixels.
 * podracer_art.h (the frame table) and files/splash.bin (14 KB of packed frames) were generated
 * together and must match. The Flipper unpacks splash.bin to the SD card, and it's in memory only while
 * the splash is on. pod_decode() rebuilds each frame into the 1 KB cache in the view model. */
#include "pod_decode.h"

typedef struct {
    uint32_t step;
    PodState cache;
} SplashModel;

struct Splash {
    View* view;
    FuriTimer* timer;
    void (*done)(void* ctx);
    void* ctx;
    bool finished;
    uint8_t* art;
};

static void splash_draw(Canvas* c, void* model) {
    SplashModel* m = model;
    const uint32_t step = m->step < POD_STEPS ? m->step : POD_STEPS - 1;
    canvas_clear(c);
    canvas_draw_xbm(c, 0, 0, 128, 64, pod_decode(&m->cache, step));
}

static void splash_finish(Splash* s) {
    if(s->finished) return;
    s->finished = true;
    furi_timer_stop(s->timer);
    if(s->done) s->done(s->ctx);
}

static void splash_tick(void* ctx) {
    Splash* s = ctx;
    bool end = false;
    with_view_model(
        s->view,
        SplashModel * m,
        {
            m->step++;
            end = m->step >= POD_STEPS;
        },
        true);
    if(end) splash_finish(s);
}

static bool splash_input(InputEvent* e, void* ctx) {
    Splash* s = ctx;
    /* Back: leave the app (back to where it was opened from). Any other key: skip to the start
     * screen. Acts on the completed press (Short/Long), so the start screen doesn't also get it
     * and select its first item. */
    if(e->key == InputKeyBack) return false;
    if(e->type == InputTypeShort || e->type == InputTypeLong) splash_finish(s);
    return true;
}

static void splash_enter(void* ctx) {
    Splash* s = ctx;
    s->finished = false;
    if(!s->art) { /* the file is missing: straight to the start screen */
        splash_finish(s);
        return;
    }
    with_view_model(
        s->view,
        SplashModel * m,
        {
            m->step = 0;
            m->cache.next = 0;
        },
        true);
    furi_timer_start(s->timer, furi_ms_to_ticks(1000 / POD_FPS));
}

static void splash_exit(void* ctx) {
    Splash* s = ctx;
    furi_timer_stop(s->timer);
}

Splash* splash_alloc(void (*done)(void* ctx), void* ctx) {
    Splash* s = malloc(sizeof(Splash));
    memset(s, 0, sizeof(Splash));
    s->done = done;
    s->ctx = ctx;
    s->view = view_alloc();
    view_allocate_model(s->view, ViewModelTypeLocking, sizeof(SplashModel));
    view_set_context(s->view, s);
    view_set_draw_callback(s->view, splash_draw);
    view_set_input_callback(s->view, splash_input);
    view_set_enter_callback(s->view, splash_enter);
    view_set_exit_callback(s->view, splash_exit);
    s->timer = furi_timer_alloc(splash_tick, FuriTimerTypePeriodic, s);

    s->art = malloc(POD_STREAM_SIZE);
    Storage* st = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(st);
    if(!storage_file_open(f, APP_ASSETS_PATH("splash.bin"), FSAM_READ, FSOM_OPEN_EXISTING) ||
       storage_file_read(f, s->art, POD_STREAM_SIZE) != POD_STREAM_SIZE) {
        free(s->art);
        s->art = NULL;
    }
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
    with_view_model(s->view, SplashModel * m, { m->cache.pod_stream = s->art; }, false);
    return s;
}

View* splash_get_view(Splash* s) {
    return s->view;
}

void splash_free(Splash* s) {
    furi_timer_stop(s->timer);
    furi_timer_free(s->timer);
    view_free(s->view);
    free(s->art);
    free(s);
}

/* ---------------- start screen ---------------- */

#define START_MAX  5
#define START_ROWS 4 /* rows on screen; the list scrolls when there are more */

typedef struct {
    bool has_chip;
    uint8_t cursor; /* index into the available items */
} StartModel;

struct Start {
    View* view;
    void (*select)(void* ctx, StartItem item);
    void* ctx;
};

static const char* const start_labels[] = {
    [StartToy] = "Classic CommTech Mode",
    [StartAll] = "Advanced CommTech Mode",
    [StartReplay] = "Play again",
    [StartSaved] = "Saved chips",
    [StartSettings] = "Settings",
};

static uint32_t start_items(const StartModel* m, StartItem* out) {
    uint32_t n = 0;
    out[n++] = StartToy;
    out[n++] = StartAll;
    if(m->has_chip) out[n++] = StartReplay;
    out[n++] = StartSaved;
    out[n++] = StartSettings;
    return n;
}

/* the app icon (a CommTech chip), 10 x 10, one row per byte pair, bit 0 = left */
static const uint8_t icon_reader[] = {
    0x00, 0x00, 0x00, 0x00, 0xFE, 0x00, 0x01, 0x03, 0xDD, 0x02,
    0xD5, 0x02, 0x1D, 0x02, 0x01, 0x02, 0xFE, 0x01, 0x00, 0x00,
};

static void start_draw(Canvas* c, void* model) {
    const StartModel* m = model;
    canvas_clear(c);
    canvas_draw_xbm(c, 1, 1, 10, 10, icon_reader);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 14, 10, "CommTech Reader");
    canvas_draw_line(c, 0, 13, 127, 13);
    canvas_set_font(c, FontSecondary); /* only the title is bold */
    StartItem items[START_MAX];
    const uint32_t n = start_items(m, items);
    const uint32_t top = m->cursor < START_ROWS ? 0 : m->cursor - START_ROWS + 1;
    if(n > START_ROWS) elements_scrollbar_pos(c, 128, 15, 48, m->cursor, n);
    const uint8_t width = n > START_ROWS ? 123 : 128;
    for(uint32_t i = top; i < n && i < top + START_ROWS; i++) {
        const int32_t y = 15 + (int32_t)(i - top) * 12;
        if(i == m->cursor) {
            canvas_draw_rbox(c, 0, y, width, 12, 2);
            canvas_set_color(c, ColorWhite);
        }
        canvas_draw_str(c, 4, y + 9, start_labels[items[i]]);
        canvas_set_color(c, ColorBlack);
    }
}

static bool start_input(InputEvent* e, void* ctx) {
    Start* s = ctx;
    if(e->type != InputTypeShort && e->type != InputTypeRepeat) return false;
    if(e->key == InputKeyBack) return false;
    StartItem chosen = StartSettings;
    bool select = false;
    with_view_model(
        s->view,
        StartModel * m,
        {
            StartItem items[START_MAX];
            const uint32_t n = start_items(m, items);
            if(e->key == InputKeyUp) m->cursor = (m->cursor + n - 1) % n;
            if(e->key == InputKeyDown) m->cursor = (m->cursor + 1) % n;
            if(e->key == InputKeyOk && e->type == InputTypeShort) {
                chosen = items[m->cursor];
                select = true;
            }
        },
        true);
    if(select && s->select) s->select(s->ctx, chosen);
    return true;
}

Start* start_alloc(void (*select)(void* ctx, StartItem item), void* ctx) {
    Start* s = malloc(sizeof(Start));
    s->select = select;
    s->ctx = ctx;
    s->view = view_alloc();
    view_allocate_model(s->view, ViewModelTypeLocking, sizeof(StartModel));
    view_set_context(s->view, s);
    view_set_draw_callback(s->view, start_draw);
    view_set_input_callback(s->view, start_input);
    return s;
}

View* start_get_view(Start* s) {
    return s->view;
}

void start_free(Start* s) {
    view_free(s->view);
    free(s);
}

void start_set(Start* s, bool has_chip, uint8_t mode) {
    with_view_model(
        s->view,
        StartModel * m,
        {
            const bool first = !m->has_chip && m->cursor == 0;
            /* keep the cursor on the same item when "Play again" appears */
            if(has_chip && !m->has_chip && m->cursor >= 2) m->cursor++;
            if(!has_chip && m->has_chip && m->cursor >= 3) m->cursor--;
            m->has_chip = has_chip;
            if(first) m->cursor = mode ? 0 : 1;
        },
        true);
}
