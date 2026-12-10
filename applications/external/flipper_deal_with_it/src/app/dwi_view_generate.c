#include "include/app/dwi_view_generate.h"

#include "include/app/dwi_font.h"
#include "include/app/dwi_glasses.h"
#include "include/domain/dwi_progress.h"
#include "include/domain/dwi_reveal.h"
#include "include/domain/dwi_text.h"

#include <gui/canvas.h>
#include <string.h>

#define TEXT_X              4
#define TEXT_FIRST_BASELINE 26
#define STATUS_BASELINE     56
#define HINT_BASELINE       62
#define SCREEN_W            128
#define MARGIN              4
#define BAR_X               MARGIN
#define BAR_Y               58
#define BAR_H               6
#define GLYPH_PIXELS        (DWI_GLYPH_W * DWI_GLYPH_H)
#define ARROW_LEN           6
#define ARROW_GAP           3
#define ARROW_RISE          3

struct DwiViewGenerate {
    View* view;
    DwiGenerateInputCb cb;
    void* cb_ctx;
};

static uint8_t piece_of(const DwiGenerateFrame* f, uint8_t index) {
    uint8_t piece = 0;
    while(piece + 1 < DWI_PIECES && index >= f->piece_start[piece + 1]) {
        piece++;
    }
    return piece;
}

static void draw_glyph_noise(
    Canvas* canvas,
    const DwiGenerateFrame* f,
    uint8_t piece,
    uint16_t glyph,
    int32_t x,
    int32_t y) {
    for(uint16_t i = 0; i < GLYPH_PIXELS; i++) {
        uint16_t pixel = (uint16_t)(glyph * GLYPH_PIXELS + i);
        if(dwi_reveal_fixed(pixel, f->piece_permille[piece], f->seed)) {
            continue;
        }
        bool lit = dwi_reveal_noise(pixel, f->frame, f->seed);
        canvas_set_color(canvas, lit ? ColorBlack : ColorWhite);
        canvas_draw_dot(canvas, x + i % DWI_GLYPH_W, y + i / DWI_GLYPH_W);
    }
    canvas_set_color(canvas, ColorBlack);
}

static void draw_line(Canvas* canvas, const DwiGenerateFrame* f, uint8_t line) {
    char latin1[DWI_LINE_CHARS + 1];
    char utf8[2 * DWI_LINE_CHARS + 1];
    uint8_t start = f->layout.start[line];
    uint8_t len = f->layout.len[line];
    memcpy(latin1, f->text + start, len);
    latin1[len] = '\0';
    dwi_latin1_to_utf8(latin1, utf8, sizeof(utf8));
    int32_t baseline = TEXT_FIRST_BASELINE + line * DWI_GLYPH_H;
    canvas_draw_str(canvas, TEXT_X, baseline, utf8);

    for(uint8_t col = 0; col < len; col++) {
        uint8_t piece = piece_of(f, (uint8_t)(start + col));
        if(latin1[col] != ' ' && f->piece_permille[piece] < DWI_PROGRESS_FULL) {
            draw_glyph_noise(
                canvas,
                f,
                piece,
                (uint16_t)(line * DWI_LINE_CHARS + col),
                TEXT_X + col * DWI_GLYPH_W,
                baseline - DWI_GLYPH_ASCENT);
        }
    }
}

static int32_t utf8_width(const char* utf8) {
    int32_t glyphs = 0;
    for(const char* p = utf8; *p != '\0'; p++) {
        glyphs += (*p & 0xC0) != 0x80;
    }
    return glyphs * DWI_GLYPH_W;
}

static void draw_bar(Canvas* canvas, uint16_t permille) {
    canvas_draw_frame(canvas, BAR_X, BAR_Y, DWI_LINE_PX, BAR_H);
    canvas_draw_box(canvas, BAR_X, BAR_Y, DWI_LINE_PX * permille / DWI_PROGRESS_FULL, BAR_H);
}

static void draw_hint(Canvas* canvas, const char* hint) {
    int32_t arrow_x = SCREEN_W - MARGIN - ARROW_LEN;
    int32_t text_x = arrow_x - ARROW_GAP - utf8_width(hint);
    canvas_draw_str(canvas, text_x, HINT_BASELINE, hint);
    int32_t y = HINT_BASELINE - ARROW_RISE;
    canvas_draw_line(canvas, arrow_x, y, arrow_x + ARROW_LEN - 1, y);
    canvas_draw_line(canvas, arrow_x + ARROW_LEN - 3, y - 2, arrow_x + ARROW_LEN - 1, y);
    canvas_draw_line(canvas, arrow_x + ARROW_LEN - 3, y + 2, arrow_x + ARROW_LEN - 1, y);
}

// cppcheck-suppress constParameterCallback
static void draw_cb(Canvas* canvas, void* model) {
    const DwiGenerateFrame* f = model;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_custom_u8g2_font(canvas, dwi_font_6x10);
    if(f->text != NULL) {
        for(uint8_t line = 0; line < f->layout.count; line++) {
            draw_line(canvas, f, line);
        }
    }
    if(f->phase != DwiPhaseCollecting) {
        dwi_glasses_draw(canvas, (SCREEN_W - DWI_GLASSES_DRAWN_W) / 2, f->glasses_y);
    }
    if(f->phase == DwiPhaseDone) {
        draw_hint(canvas, f->hint);
    } else {
        draw_bar(canvas, f->permille);
        if(f->phase == DwiPhaseCollecting) {
            canvas_draw_str(
                canvas, (SCREEN_W - utf8_width(f->status)) / 2, STATUS_BASELINE, f->status);
        }
    }
}

// cppcheck-suppress constParameterCallback
static bool input_cb(InputEvent* event, void* context) {
    DwiViewGenerate* v = context;
    if(event->type != InputTypeShort || v->cb == NULL) {
        return false;
    }
    if(event->key == InputKeyOk) {
        v->cb(v->cb_ctx, DwiGenerateInputOk);
        return true;
    }
    if(event->key == InputKeyRight) {
        v->cb(v->cb_ctx, DwiGenerateInputAgain);
        return true;
    }
    return false;
}

DwiViewGenerate* dwi_view_generate_alloc(void) {
    DwiViewGenerate* v = malloc(sizeof(*v));
    v->cb = NULL;
    v->cb_ctx = NULL;
    v->view = view_alloc();
    view_set_context(v->view, v);
    view_allocate_model(v->view, ViewModelTypeLocking, sizeof(DwiGenerateFrame));
    view_set_draw_callback(v->view, draw_cb);
    view_set_input_callback(v->view, input_cb);
    return v;
}

void dwi_view_generate_free(DwiViewGenerate* v) {
    view_free(v->view);
    free(v);
}

View* dwi_view_generate_get_view(const DwiViewGenerate* v) {
    return v->view;
}

void dwi_view_generate_set_input_callback(DwiViewGenerate* v, DwiGenerateInputCb cb, void* ctx) {
    v->cb = cb;
    v->cb_ctx = ctx;
}

void dwi_view_generate_set_frame(DwiViewGenerate* v, const DwiGenerateFrame* frame) {
    with_view_model(v->view, DwiGenerateFrame * model, { *model = *frame; }, true);
}
