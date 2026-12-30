#include "ui_helpers.h"
#include <furi.h>
#include <stddef.h>

UiOffset ui_jiggle_offset(uint32_t phase) {
    static const UiOffset steps[] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
    uint32_t frame = furi_get_tick() / furi_ms_to_ticks(UI_JIGGLE_PERIOD_MS);
    UiOffset step = steps[(frame + phase) % COUNT_OF(steps)];
    return (UiOffset){step.x * UI_JIGGLE_AMOUNT, step.y * UI_JIGGLE_AMOUNT};
}

void ui_draw_rbutton_bg(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    int32_t w,
    int32_t h,
    bool selected,
    bool pressed) {
    if(selected && pressed) {
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_rbox(canvas, x, y + 1, w, h, 3);
        canvas_set_color(canvas, ColorWhite);
    } else if(selected) {
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_rbox(canvas, x, y, w, h + 1, 3);
        canvas_set_color(canvas, ColorWhite);
    } else {
        /* Draw 1px-lower rounded frame for bottom depth including border radius */
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_rframe(canvas, x, y + 1, w, h, 3);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_rbox(canvas, x + 1, y + 1, w - 2, h - 2, 2);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_rframe(canvas, x, y, w, h, 3);
    }
}

void ui_draw_chevron_button(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    int32_t w,
    int32_t h,
    bool point_up,
    bool selected,
    bool pressed) {
    /* Inner button is inset by 2px horizontally so outer rocker rails frame it */
    int32_t ix = x + 2;
    int32_t iw = w - 4;
    int32_t tip_l = ix + (iw - 1) / 2;
    int32_t tip_r = ix + iw / 2;
    int32_t tip_h = tip_l - ix;
    if(tip_h > h - 4) tip_h = h - 4;

    canvas_set_color(canvas, ColorBlack);

    if(point_up) {
        int32_t rail_top = y + tip_h;
        int32_t rail_bot = y + h + 3;
        canvas_draw_line(canvas, x, rail_top, x, rail_bot);
        canvas_draw_line(canvas, x + w - 1, rail_top, x + w - 1, rail_bot);
    } else {
        int32_t rail_top = y - 3;
        int32_t rail_bot = y + h - 1 - tip_h;
        canvas_draw_line(canvas, x, rail_top, x, rail_bot);
        canvas_draw_line(canvas, x + w - 1, rail_top, x + w - 1, rail_bot);
    }

    if(selected && pressed) {
        int32_t py = y + 1;
        for(int32_t dy = 0; dy < h; dy++) {
            int32_t d = point_up ? dy : (h - 1 - dy);
            int32_t lx = (d < tip_h) ? (tip_l - d) : ix;
            int32_t rx = (d < tip_h) ? (tip_r + d) : (ix + iw - 1);
            canvas_draw_line(canvas, lx, py + dy, rx, py + dy);
        }
        canvas_set_color(canvas, ColorWhite);
    } else if(selected) {
        for(int32_t dy = 0; dy < h; dy++) {
            int32_t d = point_up ? dy : (h - 1 - dy);
            int32_t lx = (d < tip_h) ? (tip_l - d) : ix;
            int32_t rx = (d < tip_h) ? (tip_r + d) : (ix + iw - 1);
            canvas_draw_line(canvas, lx, y + dy, rx, y + dy);
        }
        if(point_up) {
            canvas_draw_line(canvas, ix, y + h, ix + iw - 1, y + h);
        } else {
            int32_t shoulder_y = y + h - 1 - tip_h;
            canvas_draw_line(canvas, ix, shoulder_y + 1, tip_l, y + h);
            canvas_draw_line(canvas, ix + iw - 1, shoulder_y + 1, tip_r, y + h);
            canvas_draw_line(canvas, tip_l, y + h, tip_r, y + h);
        }
        canvas_set_color(canvas, ColorWhite);
    } else {
        if(point_up) {
            int32_t shoulder_y = y + tip_h;
            canvas_draw_line(canvas, tip_l, y, tip_r, y);
            canvas_draw_line(canvas, tip_l, y, ix, shoulder_y);
            canvas_draw_line(canvas, tip_r, y, ix + iw - 1, shoulder_y);
            canvas_draw_line(canvas, ix, shoulder_y, ix, y + h);
            canvas_draw_line(canvas, ix + iw - 1, shoulder_y, ix + iw - 1, y + h);
            canvas_draw_line(canvas, ix, y + h - 1, ix + iw - 1, y + h - 1);
            canvas_draw_line(canvas, ix, y + h, ix + iw - 1, y + h);
        } else {
            int32_t shoulder_y = y + h - 1 - tip_h;
            canvas_draw_line(canvas, ix, y, ix + iw - 1, y);
            canvas_draw_line(canvas, ix, y, ix, shoulder_y + 1);
            canvas_draw_line(canvas, ix + iw - 1, y, ix + iw - 1, shoulder_y + 1);
            canvas_draw_line(canvas, ix, shoulder_y, tip_l, y + h - 1);
            canvas_draw_line(canvas, ix + iw - 1, shoulder_y, tip_r, y + h - 1);
            canvas_draw_line(canvas, tip_l, y + h - 1, tip_r, y + h - 1);
            canvas_draw_line(canvas, ix, shoulder_y + 1, tip_l, y + h);
            canvas_draw_line(canvas, ix + iw - 1, shoulder_y + 1, tip_r, y + h);
            canvas_draw_line(canvas, tip_l, y + h, tip_r, y + h);
        }
    }
}

void ui_draw_power_icon(Canvas* canvas, int32_t cx, int32_t cy, bool selected) {
    Color fg = selected ? ColorWhite : ColorBlack;
    Color bg = selected ? ColorBlack : ColorWhite;

    canvas_set_color(canvas, fg);
    canvas_draw_circle(canvas, cx, cy + 1, 5);
    canvas_set_color(canvas, bg);
    canvas_draw_box(canvas, cx - 2, cy - 5, 5, 4);
    canvas_set_color(canvas, fg);
    canvas_draw_line(canvas, cx, cy - 6, cx, cy);
}

void ui_draw_mute_icon(Canvas* canvas, int32_t cx, int32_t cy, bool selected) {
    canvas_set_color(canvas, selected ? ColorWhite : ColorBlack);
    canvas_draw_box(canvas, cx - 6, cy - 2, 3, 5);
    canvas_draw_line(canvas, cx - 3, cy - 2, cx, cy - 5);
    canvas_draw_line(canvas, cx - 3, cy + 2, cx, cy + 5);
    canvas_draw_line(canvas, cx, cy - 5, cx, cy + 5);
    canvas_draw_line(canvas, cx + 3, cy - 2, cx + 7, cy + 2);
    canvas_draw_line(canvas, cx + 7, cy - 2, cx + 3, cy + 2);
}

void ui_draw_arrow_icon(Canvas* canvas, int32_t cx, int32_t cy, char dir) {
    if(dir == '^') {
        canvas_draw_line(canvas, cx - 1, cy - 2, cx - 4, cy + 1);
        canvas_draw_line(canvas, cx, cy - 2, cx + 3, cy + 1);
        canvas_draw_line(canvas, cx - 1, cy - 1, cx - 4, cy + 2);
        canvas_draw_line(canvas, cx, cy - 1, cx + 3, cy + 2);
    } else if(dir == 'v') {
        canvas_draw_line(canvas, cx - 1, cy + 2, cx - 4, cy - 1);
        canvas_draw_line(canvas, cx, cy + 2, cx + 3, cy - 1);
        canvas_draw_line(canvas, cx - 1, cy + 1, cx - 4, cy - 2);
        canvas_draw_line(canvas, cx, cy + 1, cx + 3, cy - 2);
    } else if(dir == '<') {
        canvas_draw_line(canvas, cx - 2, cy, cx + 1, cy - 3);
        canvas_draw_line(canvas, cx - 2, cy, cx + 1, cy + 3);
        canvas_draw_line(canvas, cx - 1, cy, cx + 2, cy - 3);
        canvas_draw_line(canvas, cx - 1, cy, cx + 2, cy + 3);
    } else if(dir == '>') {
        canvas_draw_line(canvas, cx + 2, cy, cx - 1, cy - 3);
        canvas_draw_line(canvas, cx + 2, cy, cx - 1, cy + 3);
        canvas_draw_line(canvas, cx + 1, cy, cx - 2, cy - 3);
        canvas_draw_line(canvas, cx + 1, cy, cx - 2, cy + 3);
    }
}

void ui_draw_plus_icon(Canvas* canvas, int32_t cx, int32_t cy) {
    canvas_draw_box(canvas, cx - 4, cy - 1, 8, 2);
    canvas_draw_box(canvas, cx - 1, cy - 4, 2, 8);
}

void ui_draw_minus_icon(Canvas* canvas, int32_t cx, int32_t cy) {
    canvas_draw_box(canvas, cx - 4, cy - 1, 8, 2);
}

void ui_draw_hamburger_icon(Canvas* canvas, int32_t cx, int32_t cy) {
    canvas_draw_line(canvas, cx - 4, cy - 3, cx + 4, cy - 3);
    canvas_draw_line(canvas, cx - 4, cy, cx + 4, cy);
    canvas_draw_line(canvas, cx - 4, cy + 3, cx + 4, cy + 3);
}

void ui_draw_return_icon(Canvas* canvas, int32_t cx, int32_t cy) {
    int32_t x = cx - 4;
    int32_t y = cy - 4;

    canvas_draw_dot(canvas, x + 2, y + 0);
    canvas_draw_line(canvas, x + 1, y + 1, x + 2, y + 1);
    canvas_draw_line(canvas, x + 0, y + 2, x + 6, y + 2);
    canvas_draw_line(canvas, x + 1, y + 3, x + 2, y + 3);
    canvas_draw_dot(canvas, x + 2, y + 4);

    canvas_draw_dot(canvas, x + 7, y + 3);
    canvas_draw_line(canvas, x + 8, y + 4, x + 8, y + 5);
    canvas_draw_dot(canvas, x + 7, y + 6);
    canvas_draw_line(canvas, x + 3, y + 7, x + 6, y + 7);
}

void ui_draw_source_icon(Canvas* canvas, int32_t cx, int32_t cy) {
    canvas_draw_frame(canvas, cx - 5, cy - 4, 8, 9);
    canvas_draw_line(canvas, cx - 1, cy, cx + 5, cy);
    canvas_draw_line(canvas, cx + 5, cy, cx + 2, cy - 3);
    canvas_draw_line(canvas, cx + 5, cy, cx + 2, cy + 3);
}

void ui_draw_unassigned_dot(Canvas* canvas, int32_t x, int32_t y, bool selected) {
    canvas_set_color(canvas, selected ? ColorWhite : ColorBlack);
    canvas_draw_box(canvas, x, y, 2, 2);
}

/* Compact 5px-tall pixel font (up to 4px wide per glyph, 1px spacing) */
typedef struct {
    char ch;
    uint8_t width;
    uint8_t rows[5]; /* MSB-aligned within `width` bits */
} TinyGlyph;

static const TinyGlyph tiny_font[] = {
    {' ', 2, {0, 0, 0, 0, 0}},
    {':', 1, {0b0, 0b1, 0b0, 0b1, 0b0}},
    {'>', 3, {0b100, 0b010, 0b001, 0b010, 0b100}},
    {'/', 3, {0b001, 0b001, 0b010, 0b100, 0b100}},
    {'_', 3, {0b000, 0b000, 0b000, 0b000, 0b111}},
    {'.', 1, {0b0, 0b0, 0b0, 0b0, 0b1}},
    {'-', 3, {0b000, 0b000, 0b111, 0b000, 0b000}},
    {'(', 2, {0b01, 0b10, 0b10, 0b10, 0b01}},
    {')', 2, {0b10, 0b01, 0b01, 0b01, 0b10}},
    {'A', 3, {0b010, 0b101, 0b111, 0b101, 0b101}},
    {'B', 3, {0b110, 0b101, 0b110, 0b101, 0b110}},
    {'C', 3, {0b011, 0b100, 0b100, 0b100, 0b011}},
    {'D', 3, {0b110, 0b101, 0b101, 0b101, 0b110}},
    {'E', 3, {0b111, 0b100, 0b110, 0b100, 0b111}},
    {'F', 3, {0b111, 0b100, 0b110, 0b100, 0b100}},
    {'G', 3, {0b011, 0b100, 0b101, 0b101, 0b011}},
    {'H', 3, {0b101, 0b101, 0b111, 0b101, 0b101}},
    {'I', 3, {0b111, 0b010, 0b010, 0b010, 0b111}},
    {'J', 3, {0b001, 0b001, 0b001, 0b101, 0b010}},
    {'K', 3, {0b101, 0b101, 0b110, 0b101, 0b101}},
    {'L', 3, {0b100, 0b100, 0b100, 0b100, 0b111}},
    {'M', 5, {0b10001, 0b11011, 0b10101, 0b10001, 0b10001}},
    {'N', 4, {0b1001, 0b1101, 0b1011, 0b1001, 0b1001}},
    {'O', 3, {0b010, 0b101, 0b101, 0b101, 0b010}},
    {'P', 3, {0b110, 0b101, 0b110, 0b100, 0b100}},
    {'Q', 3, {0b010, 0b101, 0b101, 0b111, 0b011}},
    {'R', 3, {0b110, 0b101, 0b110, 0b101, 0b101}},
    {'S', 3, {0b011, 0b100, 0b010, 0b001, 0b110}},
    {'T', 3, {0b111, 0b010, 0b010, 0b010, 0b010}},
    {'U', 3, {0b101, 0b101, 0b101, 0b101, 0b111}},
    {'V', 3, {0b101, 0b101, 0b101, 0b101, 0b010}},
    {'W', 5, {0b10001, 0b10001, 0b10101, 0b11011, 0b10001}},
    {'X', 3, {0b101, 0b101, 0b010, 0b101, 0b101}},
    {'Y', 3, {0b101, 0b101, 0b010, 0b010, 0b010}},
    {'Z', 3, {0b111, 0b001, 0b010, 0b100, 0b111}},
    {'0', 3, {0b111, 0b101, 0b101, 0b101, 0b111}},
    {'1', 3, {0b010, 0b110, 0b010, 0b010, 0b111}},
    {'2', 3, {0b110, 0b001, 0b010, 0b100, 0b111}},
    {'3', 3, {0b110, 0b001, 0b010, 0b001, 0b110}},
    {'4', 3, {0b101, 0b101, 0b111, 0b001, 0b001}},
    {'5', 3, {0b111, 0b100, 0b110, 0b001, 0b110}},
    {'6', 3, {0b011, 0b100, 0b111, 0b101, 0b111}},
    {'7', 3, {0b111, 0b001, 0b010, 0b010, 0b010}},
    {'8', 3, {0b111, 0b101, 0b111, 0b101, 0b111}},
    {'9', 3, {0b111, 0b101, 0b111, 0b001, 0b110}},
};

static const TinyGlyph* find_tiny_glyph(char c) {
    if(c >= 'a' && c <= 'z') {
        c = (char)(c - 'a' + 'A');
    }
    for(size_t i = 0; i < sizeof(tiny_font) / sizeof(tiny_font[0]); i++) {
        if(tiny_font[i].ch == c) {
            return &tiny_font[i];
        }
    }
    return &tiny_font[0];
}

void ui_draw_tiny_str_left(Canvas* canvas, int32_t x, int32_t y, const char* str) {
    for(const char* p = str; *p; p++) {
        const TinyGlyph* g = find_tiny_glyph(*p);
        for(int32_t row = 0; row < 5; row++) {
            uint8_t bits = g->rows[row];
            for(int32_t col = 0; col < g->width; col++) {
                if(bits & (1 << (g->width - 1 - col))) {
                    canvas_draw_dot(canvas, x + col, y + row);
                }
            }
        }
        x += g->width + 1;
    }
}

void ui_draw_tiny_str_centered(Canvas* canvas, int32_t cx, int32_t y, const char* str) {
    int32_t total_w = 0;
    for(const char* p = str; *p; p++) {
        const TinyGlyph* g = find_tiny_glyph(*p);
        total_w += g->width + 1;
    }
    if(total_w > 0) total_w -= 1;

    ui_draw_tiny_str_left(canvas, cx - total_w / 2, y, str);
}
