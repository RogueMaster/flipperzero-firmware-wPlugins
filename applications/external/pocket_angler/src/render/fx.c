// Pocket Angler - shared menu/shop drawing kit (see render_fx.h).

#include "fx.h"
#include "render.h"

#include <stddef.h>
#include <string.h>

// ---------------------------------------------------------------------------
// 5x5 / 5x6 / 3x5 icon lexicon (XBM rows, LSB first)
// ---------------------------------------------------------------------------

static const uint8_t ANCHOR_ROWS[5] = {0x04, 0x0E, 0x04, 0x15, 0x0E};
static const uint8_t ROD_ROWS[5] = {0x10, 0x08, 0x04, 0x02, 0x03};
static const uint8_t BAG_ROWS[5] = {0x0E, 0x11, 0x1F, 0x1F, 0x1F};
static const uint8_t BOOK_ROWS[5] = {0x1B, 0x1B, 0x00, 0x1B, 0x1B};
static const uint8_t LOCK_ROWS[6] = {0x0E, 0x11, 0x1F, 0x1B, 0x1B, 0x1F};
static const uint8_t STAR_ROWS[5] = {0x04, 0x0E, 0x1F, 0x0E, 0x0A};
static const uint8_t CHEV_L_ROWS[5] = {0x04, 0x02, 0x01, 0x02, 0x04};
static const uint8_t CHEV_R_ROWS[5] = {0x01, 0x02, 0x04, 0x02, 0x01};
static const uint8_t CHECK_ROWS[5] = {0x10, 0x08, 0x05, 0x02, 0x00};
static const uint8_t BOBBER_ROWS[5] = {0x02, 0x02, 0x07, 0x07, 0x02};

const FxIcon ICON_ANCHOR = {5, 5, ANCHOR_ROWS};
const FxIcon ICON_ROD = {5, 5, ROD_ROWS};
const FxIcon ICON_BAG = {5, 5, BAG_ROWS};
const FxIcon ICON_BOOK = {5, 5, BOOK_ROWS};
const FxIcon ICON_LOCK = {5, 6, LOCK_ROWS};
const FxIcon ICON_STAR = {5, 5, STAR_ROWS};
const FxIcon ICON_CHEV_L = {3, 5, CHEV_L_ROWS};
const FxIcon ICON_CHEV_R = {3, 5, CHEV_R_ROWS};
const FxIcon ICON_CHECK = {5, 5, CHECK_ROWS};
const FxIcon ICON_BOBBER = {3, 5, BOBBER_ROWS};

void icon_draw(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    const FxIcon* icon,
    uint8_t scale,
    Color color) {
    if(icon == NULL || icon->rows == NULL || scale == 0) return;
    canvas_set_color(canvas, color);
    for(uint8_t row = 0; row < icon->h; row++) {
        uint8_t bits = icon->rows[row];
        for(uint8_t col = 0; col < icon->w; col++) {
            if(bits & (uint8_t)(1u << col)) {
                canvas_draw_box(
                    canvas, x + (int32_t)col * scale, y + (int32_t)row * scale, scale, scale);
            }
        }
    }
}

// ---------------------------------------------------------------------------
// 3x5 pixel font
// ---------------------------------------------------------------------------

// Glyph rows from the Direction 4 F35 table: 3 bits per row, LSB = left.
static const uint8_t F35_SPACE[5] = {0, 0, 0, 0, 0};
static const uint8_t F35_MAP[][5] = {
    // A..Z
    {2, 5, 7, 5, 5},
    {3, 5, 3, 5, 3},
    {6, 1, 1, 1, 6},
    {3, 5, 5, 5, 3},
    {7, 1, 3, 1, 7},
    {7, 1, 3, 1, 1},
    {6, 1, 5, 5, 6},
    {5, 5, 7, 5, 5},
    {7, 2, 2, 2, 7},
    {4, 4, 4, 5, 2},
    {5, 5, 3, 5, 5},
    {1, 1, 1, 1, 7},
    {5, 7, 7, 5, 5},
    {7, 5, 5, 5, 5},
    {2, 5, 5, 5, 2},
    {3, 5, 3, 1, 1},
    {2, 5, 5, 3, 6},
    {3, 5, 3, 5, 5},
    {6, 1, 2, 4, 3},
    {7, 2, 2, 2, 2},
    {5, 5, 5, 5, 7},
    {5, 5, 5, 5, 2},
    {5, 5, 7, 7, 5},
    {5, 5, 2, 5, 5},
    {5, 5, 2, 2, 2},
    {7, 4, 2, 1, 7},
    // 0..9 (Direction 6 digit shapes; letters use the Direction 4 stamp font)
    {7, 5, 5, 5, 7},
    {2, 3, 2, 2, 7},
    {3, 4, 2, 1, 7},
    {3, 4, 2, 4, 3},
    {5, 5, 7, 4, 4},
    {7, 1, 3, 4, 3},
    {6, 1, 7, 5, 7},
    {7, 4, 2, 2, 2},
    {7, 5, 7, 5, 7},
    {7, 5, 7, 4, 7},
};

static const uint8_t* pix_glyph(char ch) {
    if(ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
    if(ch >= 'A' && ch <= 'Z') return F35_MAP[ch - 'A'];
    if(ch >= '0' && ch <= '9') return F35_MAP[26 + (ch - '0')];
    switch(ch) {
    case '!': {
        static const uint8_t g[5] = {2, 2, 2, 0, 2};
        return g;
    }
    case '+': {
        static const uint8_t g[5] = {0, 2, 7, 2, 0};
        return g;
    }
    case '-': {
        static const uint8_t g[5] = {0, 0, 7, 0, 0};
        return g;
    }
    case '/': {
        static const uint8_t g[5] = {4, 4, 2, 1, 1};
        return g;
    }
    case '.': {
        static const uint8_t g[5] = {0, 0, 0, 0, 2};
        return g;
    }
    case '?': {
        static const uint8_t g[5] = {7, 1, 2, 0, 2};
        return g;
    }
    default:
        return F35_SPACE;
    }
}

int32_t pix_width(const char* s, uint8_t scale) {
    if(s == NULL) return 0;
    int32_t n = 0;
    while(s[n] != '\0')
        n++;
    if(n <= 0) return 0;
    return (n - 1) * 4 * (int32_t)scale + 3 * (int32_t)scale;
}

void pix_draw(
    Canvas* canvas,
    int32_t x,
    int32_t ytop,
    const char* s,
    uint8_t scale,
    Color color,
    bool outline) {
    if(s == NULL || scale == 0) return;
    if(outline) {
        int32_t pen = x;
        for(const char* p = s; *p != '\0'; p++, pen += 4 * (int32_t)scale) {
            const uint8_t* rows = pix_glyph(*p);
            canvas_set_color(canvas, ColorWhite);
            for(int32_t r = 0; r < 5; r++) {
                for(int32_t k = 0; k < 3; k++) {
                    if(rows[r] & (1u << k)) {
                        canvas_draw_box(
                            canvas,
                            pen + k * (int32_t)scale - 1,
                            ytop + r * (int32_t)scale - 1,
                            (size_t)scale + 2,
                            (size_t)scale + 2);
                    }
                }
            }
        }
    }
    canvas_set_color(canvas, color);
    int32_t pen = x;
    for(const char* p = s; *p != '\0'; p++, pen += 4 * (int32_t)scale) {
        const uint8_t* rows = pix_glyph(*p);
        for(int32_t r = 0; r < 5; r++) {
            for(int32_t k = 0; k < 3; k++) {
                if(rows[r] & (1u << k)) {
                    canvas_draw_box(
                        canvas, pen + k * (int32_t)scale, ytop + r * (int32_t)scale, scale, scale);
                }
            }
        }
    }
}

void pix_draw_centered(
    Canvas* canvas,
    int32_t cx,
    int32_t ytop,
    const char* s,
    uint8_t scale,
    Color color,
    bool outline) {
    int32_t w = pix_width(s, scale);
    pix_draw(canvas, cx - w / 2, ytop, s, scale, color, outline);
}

// ---------------------------------------------------------------------------
// Radial Bayer halo
// ---------------------------------------------------------------------------

static const uint8_t BAYER4[4][4] = {
    {0, 8, 2, 10},
    {12, 4, 14, 6},
    {3, 11, 1, 9},
    {15, 7, 13, 5},
};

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
    int32_t y1) {
    if(r <= 0 || x0 < 0) x0 = 0;
    if(y0 < 0) y0 = 0;
    if(x1 > 127) x1 = 127;
    if(y1 > 63) y1 = 63;
    int32_t r2 = r * r;
    canvas_set_color(canvas, color);
    for(int32_t y = y0; y <= y1; y++) {
        int32_t dy = y - cy;
        for(int32_t x = x0; x <= x1; x++) {
            int32_t dx = x - cx;
            int32_t d2 = dx * dx + dy * dy;
            if(d2 >= r2) continue;
            int32_t best = ((r2 - d2) * 16) / r2;
            if(((int32_t)strength * best) / 16 > (int32_t)BAYER4[y & 3][x & 3]) {
                canvas_draw_dot(canvas, x, y);
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Small shapes
// ---------------------------------------------------------------------------

void draw_coin(Canvas* canvas, int32_t x, int32_t y) {
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_disc(canvas, x + 2, y + 2, 2);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_dot(canvas, x + 1, y + 1);
    canvas_set_color(canvas, ColorBlack);
}

void draw_round_fill(Canvas* canvas, int32_t x, int32_t y, int32_t w, int32_t h, Color color) {
    static const int8_t INSET[4] = {4, 1, 1, 1};
    if(w <= 0 || h <= 0) return;
    canvas_set_color(canvas, color);
    for(int32_t r = 0; r < h; r++) {
        int32_t inset = 0;
        if(r < 4) {
            inset = INSET[r];
        } else if(r >= h - 4) {
            inset = INSET[h - 1 - r];
        }
        if(inset * 2 >= w) continue;
        canvas_draw_box(canvas, x + inset, y + r, (size_t)(w - 2 * inset), 1);
    }
}

void draw_round_p1(Canvas* canvas, int32_t x, int32_t y, int32_t w, int32_t h, Color color) {
    if(w < 12 || h < 6) return;
    canvas_set_color(canvas, color);
    canvas_draw_box(canvas, x, y, (size_t)w, (size_t)h);
    draw_brackets(canvas, x, y, w, h, 4, ColorWhite, 1);
}

void draw_brackets(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    int32_t w,
    int32_t h,
    int32_t arm,
    Color color,
    int32_t inset) {
    int32_t x0 = x + inset;
    int32_t y0 = y + inset;
    int32_t x1 = x + w - 1 - inset;
    int32_t y1 = y + h - 1 - inset;
    if(arm <= 0 || x1 <= x0 || y1 <= y0) return;
    if(arm > x1 - x0 + 1) arm = x1 - x0 + 1;
    if(arm > y1 - y0 + 1) arm = y1 - y0 + 1;
    canvas_set_color(canvas, color);
    // top-left
    canvas_draw_box(canvas, x0, y0, (size_t)arm, 1);
    canvas_draw_box(canvas, x0, y0, 1, (size_t)arm);
    // top-right
    canvas_draw_box(canvas, x1 - arm + 1, y0, (size_t)arm, 1);
    canvas_draw_box(canvas, x1, y0, 1, (size_t)arm);
    // bottom-left
    canvas_draw_box(canvas, x0, y1, (size_t)arm, 1);
    canvas_draw_box(canvas, x0, y1 - arm + 1, 1, (size_t)arm);
    // bottom-right
    canvas_draw_box(canvas, x1 - arm + 1, y1, (size_t)arm, 1);
    canvas_draw_box(canvas, x1, y1 - arm + 1, 1, (size_t)arm);
}

// ---------------------------------------------------------------------------
// Fish helpers
// ---------------------------------------------------------------------------

void draw_fish_color(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    uint8_t index,
    uint8_t scale,
    bool flip,
    Color color) {
    if(scale == 0) return;
    uint8_t flags = flip ? SPR_FLIP : 0u;
    if(color == ColorWhite) flags |= SPR_INVERT;
    draw_spr(canvas, fish_sprite(index, false, false), x, y, scale, flags);
}

void draw_fish_outlined(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    uint8_t index,
    uint8_t scale,
    bool flip) {
    if(scale == 0) return;
    uint8_t species = index < FISH_SPECIES_COUNT ? index : 0;
    uint8_t flags = flip ? SPR_FLIP : 0u;
    draw_spr(canvas, SPR_FISH_O[species], x - (int32_t)scale, y - (int32_t)scale, scale, flags);
}

void draw_fish_checker(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    uint8_t index,
    uint8_t scale,
    Color color) {
    if(scale == 0) return;
    uint8_t flags = SPR_CHECKER;
    if(color == ColorWhite) flags |= SPR_INVERT;
    draw_spr(canvas, fish_sprite(index, false, false), x, y, scale, flags);
}

// ---------------------------------------------------------------------------
// Tiny 3-level ASCII sprites
// ---------------------------------------------------------------------------

#define SPR3_MAX 16

static void spr3_cell(
    const char* const* rows,
    int32_t w,
    int32_t h,
    int32_t r,
    int32_t c,
    bool* ink,
    bool* opaque) {
    *ink = false;
    *opaque = false;
    if(r < 0 || r >= h || c < 0 || c >= w) return;
    char ch = rows[r][c];
    if(ch == '#') {
        *ink = true;
        *opaque = true;
    } else if(ch == '-') {
        *opaque = true;
    }
}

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
    Color color) {
    if(rows == NULL || scale == 0 || w <= 0 || h <= 0 || w > SPR3_MAX || h > SPR3_MAX) return;
    if(outline) {
        canvas_set_color(canvas, ColorWhite);
        for(int32_t r = -1; r <= h; r++) {
            for(int32_t c = -1; c <= w; c++) {
                bool ink;
                bool opaque;
                spr3_cell(rows, w, h, r, c, &ink, &opaque);
                if(opaque) continue;
                bool near = false;
                for(int32_t dr = -1; dr <= 1 && !near; dr++) {
                    for(int32_t dc = -1; dc <= 1; dc++) {
                        if(dr == 0 && dc == 0) continue;
                        bool ink2;
                        bool opaque2;
                        spr3_cell(rows, w, h, r + dr, c + dc, &ink2, &opaque2);
                        if(opaque2) {
                            near = true;
                            break;
                        }
                    }
                }
                if(near) {
                    canvas_draw_box(canvas, x + c * scale, y + r * scale, scale, scale);
                }
            }
        }
    }
    for(int32_t r = 0; r < h; r++) {
        for(int32_t c = 0; c < w; c++) {
            bool ink;
            bool opaque;
            spr3_cell(rows, w, h, r, c, &ink, &opaque);
            if(ink) {
                canvas_set_color(canvas, color);
                canvas_draw_box(canvas, x + c * scale, y + r * scale, scale, scale);
            } else if(opaque && !invert) {
                canvas_set_color(canvas, ColorWhite);
                canvas_draw_box(canvas, x + c * scale, y + r * scale, scale, scale);
            }
        }
    }
}
