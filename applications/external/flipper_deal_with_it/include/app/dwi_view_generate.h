#pragma once

#include "include/app/dwi_font.h"
#include "include/domain/dwi_corpus.h"
#include "include/domain/dwi_layout.h"

#include <gui/view.h>

#define DWI_LINE_CHARS (DWI_LINE_PX / DWI_GLYPH_W)
#define DWI_TEXT_MAX   (DWI_PIECES * DWI_PIECE_MAX + DWI_PIECES)

typedef enum {
    DwiPhaseCollecting,
    DwiPhaseDropping,
    DwiPhaseDone
} DwiPhase;

typedef enum {
    DwiGenerateInputOk,
    DwiGenerateInputAgain
} DwiGenerateInput;

/* Everything the view needs to draw one frame; a frame must be set before the view is shown. */
typedef struct {
    DwiPhase phase;
    uint32_t frame;
    uint32_t seed;
    uint16_t permille;
    uint16_t piece_permille[DWI_PIECES];
    /* Latin-1 text composed in display order, or NULL before it is picked. It must outlive the
     * view's use of it. */
    const char* text;
    DwiLayout layout;
    uint8_t piece_start[DWI_PIECES];
    int16_t glasses_y;
    /* UTF-8, drawn with the app font. */
    const char* status;
    const char* hint;
} DwiGenerateFrame;

typedef void (*DwiGenerateInputCb)(void* ctx, DwiGenerateInput input);

typedef struct DwiViewGenerate DwiViewGenerate;

DwiViewGenerate* dwi_view_generate_alloc(void);

void dwi_view_generate_free(DwiViewGenerate* v);

View* dwi_view_generate_get_view(const DwiViewGenerate* v);

/* Reports OK and → when pressed briefly; holding or repeating them is ignored. */
void dwi_view_generate_set_input_callback(DwiViewGenerate* v, DwiGenerateInputCb cb, void* ctx);

void dwi_view_generate_set_frame(DwiViewGenerate* v, const DwiGenerateFrame* frame);
