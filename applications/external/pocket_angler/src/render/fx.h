// Pocket Angler - small drawing kit shared by the menu, shop and card
// screens: 5x5/5x6 XBM icons, the 3x5 pixel font, Bayer halos, rounded fills,
// corner brackets, outlined/checker fish silhouettes and tiny ASCII sprites.
//
// Pure Canvas + GameState helpers: no furi/storage dependencies.

#pragma once

#include "../game/game.h"

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint8_t w;
    uint8_t h;
    const uint8_t* rows; // one byte per row, LSB first (bit 0 = left pixel)
} FxIcon;

// 5x5 / 5x6 / 3x5 icons from the Direction 6 lexicon.
extern const FxIcon ICON_ANCHOR;
extern const FxIcon ICON_ROD;
extern const FxIcon ICON_BAG;
extern const FxIcon ICON_BOOK;
extern const FxIcon ICON_LOCK;
extern const FxIcon ICON_STAR;
extern const FxIcon ICON_CHEV_L;
extern const FxIcon ICON_CHEV_R;
extern const FxIcon ICON_CHECK;
extern const FxIcon ICON_BOBBER;

void icon_draw(Canvas* canvas, int32_t x, int32_t y, const FxIcon* icon, uint8_t scale, Color color);

// 3x5 pixel font: glyphs A-Z, 0-9, ! + - / . ? and space. `ytop` is the top of
// the 5-row glyph box; 4*scale px advance. `outline` adds a 1-px white halo.
void pix_draw(
    Canvas* canvas,
    int32_t x,
    int32_t ytop,
    const char* s,
    uint8_t scale,
    Color color,
    bool outline);
int32_t pix_width(const char* s, uint8_t scale);
void pix_draw_centered(
    Canvas* canvas,
    int32_t cx,
    int32_t ytop,
    const char* s,
    uint8_t scale,
    Color color,
    bool outline);

// Radial 4x4 Bayer halo: dot where strength * ((r^2-d^2)*16/r^2) / 16 > bayer.
// Clip rectangle is inclusive; callers pass the visible bounds.
void draw_bayer_halo(
    Canvas* canvas,
    int32_t cx,
    int32_t cy,
    int32_t r,
    uint8_t strength,
    Color color,
    int32_t x0,
    int32_t y0,
    int32_t x1,
    int32_t y1);

// 5x5 coin disc with a white glint pixel at (x+1, y+1).
void draw_coin(Canvas* canvas, int32_t x, int32_t y);

// Filled rounded rectangle (the 4 px corner profile used by selection cards).
void draw_round_fill(Canvas* canvas, int32_t x, int32_t y, int32_t w, int32_t h, Color color);

// Second pulse frame of a selection card: 1 px outer frame, white gap and an
// inset fill (matches the Direction 6 two-frame brackets).
void draw_round_p1(Canvas* canvas, int32_t x, int32_t y, int32_t w, int32_t h, Color color);

// Corner brackets (1 px arms of length `arm`) at the corners of the rect.
void draw_brackets(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    int32_t w,
    int32_t h,
    int32_t arm,
    Color color,
    int32_t inset);

// Fish helpers using the shipped 12x5 sprites.
void draw_fish_color(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    uint8_t index,
    uint8_t scale,
    bool flip,
    Color color);
void draw_fish_outlined(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    uint8_t index,
    uint8_t scale,
    bool flip);
void draw_fish_checker(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    uint8_t index,
    uint8_t scale,
    Color color);

// Small 3-level ASCII sprites ('#' ink, '-' white detail, '.' clear) drawn at
// `scale`, optionally with a generated 1-px white halo. White detail pixels
// are skipped when drawing ink on an inverted (selected) fill.
void draw_spr3(
    Canvas* canvas,
    const char* const* rows,
    int32_t w,
    int32_t h,
    int32_t x,
    int32_t y,
    uint8_t scale,
    bool outline,
    bool invert,
    Color color);
