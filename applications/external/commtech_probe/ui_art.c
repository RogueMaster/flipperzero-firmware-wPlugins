/* Copyright (c) 2026 banquii. SPDX-License-Identifier: GPL-3.0-only */
#include "ui_art.h"

#include <furi.h>
#include <gui/canvas.h>
#include <gui/elements.h>
#include <storage/storage.h>

/* The pictures are files that the Flipper unpacks to the SD card, one in memory at a time. state_art.h
 * decodes them. */
#include "state_art.h"

#define TAG "CommTechArt"

/* Left over after loading a picture: a scan needs about 20 KB, playing 5 KB. */
#define SPARE_BLOCK (24 * 1024)
#define SPARE_FREE  (32 * 1024)
#define ART_MAX     16000 /* as in state_art.h */
#define TEXT_WIDTH  124

typedef struct {
    StateArt state;
    uint8_t file[];
} Art;

typedef struct {
    ArtKind kind;
    Art* art; /* NULL: text only */
    uint32_t step;
    char line1[48], line1_short[48], line2[40];
} ArtModel;

struct ArtView {
    View* view;
    FuriTimer* timer;
    void (*scan)(void* ctx);
    void* ctx;
    bool shown; /* the view is on screen */
    uint32_t hold_at; /* tick at which to stop moving; 0: never */
};

static const char* const art_path[] = {
    [ArtScan] = APP_ASSETS_PATH("scan.bin"),
    [ArtFailed] = APP_ASSETS_PATH("failed.bin"),
    [ArtPlay] = APP_ASSETS_PATH("play.bin"),
    [ArtEmulate] = APP_ASSETS_PATH("emulate.bin"),
};

/* Draws text centred, cut short with "..." if it's too wide. */
static void draw_fit(Canvas* c, int32_t y, char* s) {
    size_t n = strlen(s);
    while(n > 4 && canvas_string_width(c, s) > TEXT_WIDTH) {
        n--;
        memcpy(s + n - 3, "...", 4);
    }
    canvas_draw_str_aligned(c, 64, y, AlignCenter, AlignBottom, s);
}

static void art_draw(Canvas* c, void* model) {
    ArtModel* m = model;
    canvas_clear(c);
    const uint8_t* pixels = m->art ? art_frame(&m->art->state, m->step) : NULL;
    if(pixels) canvas_draw_xbm(c, 0, 0, 128, 64, pixels);
    switch(m->kind) {
    case ArtScan:
        canvas_set_font(c, FontPrimary);
        canvas_draw_str_aligned(c, 64, 50, AlignCenter, AlignBottom, "Scanning chip...");
        canvas_set_font(c, FontSecondary);
        canvas_draw_str_aligned(c, 64, 61, AlignCenter, AlignBottom, "Keep it still!");
        break;
    case ArtFailed: {
        const int32_t x = pixels ? 94 : 64;
        canvas_set_font(c, FontSecondary);
        canvas_draw_str_aligned(c, x, 15, AlignCenter, AlignBottom, "Failed to read");
        canvas_draw_str_aligned(c, x, 28, AlignCenter, AlignBottom, "the chip.");
        elements_button_center(c, "Scan");
        canvas_set_font(c, FontPrimary);
        canvas_draw_str_aligned(c, x, 41, AlignCenter, AlignBottom, "Try again!");
        break;
    }
    case ArtPlay:
        canvas_set_font(c, FontSecondary);
        draw_fit(
            c, 50, canvas_string_width(c, m->line1) <= TEXT_WIDTH ? m->line1 : m->line1_short);
        canvas_set_font(c, FontPrimary);
        canvas_draw_str_aligned(c, 64, 61, AlignCenter, AlignBottom, m->line2);
        break;
    case ArtEmulate:
        canvas_set_font(c, FontPrimary);
        canvas_draw_str_aligned(c, 64, 50, AlignCenter, AlignBottom, "Emulating");
        canvas_set_font(c, FontSecondary);
        draw_fit(c, 61, m->line2);
        break;
    }
}

static bool art_input(InputEvent* e, void* ctx) {
    ArtView* a = ctx;
    if(e->key != InputKeyOk) return false;
    bool failed;
    with_view_model(a->view, ArtModel * m, { failed = m->kind == ArtFailed; }, false);
    if(failed && e->type == InputTypeShort) a->scan(a->ctx);
    return true;
}

/* Runs in the timer thread. */
static void art_tick(void* ctx) {
    ArtView* a = ctx;
    bool stop = a->hold_at && (int32_t)(furi_get_tick() - a->hold_at) >= 0;
    if(!stop)
        with_view_model(
            a->view,
            ArtModel * m,
            {
                m->step++;
                const StateArt* s = m->art ? &m->art->state : NULL;
                stop = !s || (!s->loop && m->step + 1 >= s->count); /* settled on its last frame */
            },
            true);
    if(stop) furi_timer_stop(a->timer);
}

/* Reads a picture, or returns NULL if there's anything wrong with it or too little memory. */
static Art* art_load(const char* path) {
    Storage* st = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(st);
    Art* art = NULL;
    if(storage_file_open(f, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        const uint64_t size = storage_file_size(f);
        const size_t need = sizeof(Art) + (size_t)size;
        if(size && size <= ART_MAX && memmgr_heap_get_max_free_block() >= need + SPARE_BLOCK &&
           memmgr_get_free_heap() >= need + SPARE_FREE) {
            art = malloc(need);
            if(storage_file_read(f, art->file, size) != size ||
               !art_open(&art->state, art->file, size)) {
                free(art);
                art = NULL;
            }
        }
    }
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
    if(!art) FURI_LOG_W(TAG, "%s: text only", path);
    return art;
}

/* Takes the picture off the screen, then frees it. */
static void art_drop(ArtView* a) {
    furi_timer_stop(a->timer);
    Art* old;
    with_view_model(
        a->view,
        ArtModel * m,
        {
            old = m->art;
            m->art = NULL;
        },
        false);
    free(old);
}

void art_view_show(ArtView* a, ArtKind kind) {
    art_drop(a);
    Art* art = art_load(art_path[kind]);
    with_view_model(
        a->view,
        ArtModel * m,
        {
            m->kind = kind;
            m->art = art;
            m->step = 0;
        },
        true);
    art_view_run(a, 0);
}

void art_view_playing(
    ArtView* a,
    const char* name,
    bool character,
    uint32_t phrase,
    uint32_t count) {
    with_view_model(
        a->view,
        ArtModel * m,
        {
            snprintf(
                m->line1_short, sizeof(m->line1_short), "Playing %s...", name ? name : "chip");
            if(name && character)
                snprintf(m->line1, sizeof(m->line1), "Playing %s chip...", name);
            else
                strlcpy(m->line1, m->line1_short, sizeof(m->line1));
            snprintf(m->line2, sizeof(m->line2), "Phrase %lu of %lu", phrase, count);
        },
        true);
}

void art_view_emulating(ArtView* a, const char* name) {
    with_view_model(
        a->view,
        ArtModel * m,
        { strlcpy(m->line2, name ? name : "Scanned chip", sizeof(m->line2)); },
        true);
}

void art_view_run(ArtView* a, uint32_t ms) {
    furi_timer_stop(a->timer);
    uint32_t fps = 0;
    with_view_model(a->view, ArtModel * m, { fps = m->art ? m->art->state.fps : 0; }, false);
    if(!fps) return;
    a->hold_at = ms ? (furi_get_tick() + furi_ms_to_ticks(ms)) | 1 : 0; /* | 1: not 0 */
    furi_timer_start(a->timer, furi_ms_to_ticks(1000 / fps));
}

void art_view_hold(ArtView* a) {
    furi_timer_stop(a->timer);
}

void art_view_step(ArtView* a) {
    with_view_model(a->view, ArtModel * m, { m->step++; }, true);
}

static void art_enter(void* ctx) {
    ((ArtView*)ctx)->shown = true;
}

static void art_exit(void* ctx) {
    ((ArtView*)ctx)->shown = false;
    art_drop(ctx);
}

bool art_view_shown(const ArtView* a) {
    return a->shown;
}

ArtView* art_view_alloc(void (*scan)(void* ctx), void* ctx) {
    ArtView* a = malloc(sizeof(ArtView));
    memset(a, 0, sizeof(ArtView));
    a->scan = scan;
    a->ctx = ctx;
    a->view = view_alloc();
    view_allocate_model(a->view, ViewModelTypeLocking, sizeof(ArtModel));
    with_view_model(a->view, ArtModel * m, { memset(m, 0, sizeof(ArtModel)); }, false);
    view_set_context(a->view, a);
    view_set_draw_callback(a->view, art_draw);
    view_set_input_callback(a->view, art_input);
    view_set_enter_callback(a->view, art_enter);
    view_set_exit_callback(a->view, art_exit);
    a->timer = furi_timer_alloc(art_tick, FuriTimerTypePeriodic, a);
    return a;
}

View* art_view_get_view(ArtView* a) {
    return a->view;
}

void art_view_free(ArtView* a) {
    art_drop(a);
    furi_timer_free(a->timer);
    view_free(a->view);
    free(a);
}
