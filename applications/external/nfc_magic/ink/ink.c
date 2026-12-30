// SPDX-License-Identifier: MIT
// Copyright (c) 2026 mishamyte
#include "ink.h"

#include <string.h>
#include <stdio.h>

#define INK_FIT_MAX (48)

static float ink_clamp(float value) {
    if(!(value > 0.f)) return 0.f; // NaN lands here too
    return value > 1.f ? 1.f : value;
}

static int32_t ink_min(int32_t a, int32_t b) {
    return a < b ? a : b;
}

void ink_str_fit(Canvas* canvas, int32_t x, int32_t y, const char* str, int32_t width) {
    if(!str || width <= 0) return;
    if((int32_t)canvas_string_width(canvas, str) <= width) {
        canvas_draw_str(canvas, x, y, str);
        return;
    }
    const int32_t room = width - 2 * (int32_t)canvas_glyph_width(canvas, '.');
    if(room < 0) return;
    char buf[INK_FIT_MAX + 3];
    size_t len = 0;
    for(int32_t used = 0; len < INK_FIT_MAX && str[len]; len++) {
        used += (int32_t)canvas_glyph_width(canvas, (uint8_t)str[len]);
        if(used > room) break;
        buf[len] = str[len];
    }
    memcpy(buf + len, "..", 3);
    canvas_draw_str(canvas, x, y, buf);
}

// Right-aligned to right, never wider than max. @return the width it took
static int32_t
    ink_str_right(Canvas* canvas, int32_t right, int32_t y, const char* str, int32_t max) {
    if(!str || !str[0]) return 0;
    const int32_t width = ink_min(canvas_string_width(canvas, str), max);
    ink_str_fit(canvas, right - width, y, str, width);
    return width;
}

typedef enum {
    InkArrowLeft,
    InkArrowRight,
    InkArrowUp,
    InkArrowDown,
} InkArrow;

// A triangle size deep and 2 * size - 1 across, with its top left at x, y
static void ink_arrow(Canvas* canvas, int32_t x, int32_t y, int32_t size, InkArrow arrow) {
    for(int32_t i = 0; i < size; i++) {
        const int32_t j = (arrow == InkArrowLeft || arrow == InkArrowUp) ? size - 1 - i : i;
        const int32_t end = 2 * size - 2 - j;
        if(arrow == InkArrowLeft || arrow == InkArrowRight) {
            canvas_draw_line(canvas, x + i, y + j, x + i, y + end);
        } else {
            canvas_draw_line(canvas, x + j, y + i, x + end, y + i);
        }
    }
}

static void ink_header_draw(Canvas* canvas, const char* title, const char* info, bool adjust) {
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, 0, INK_RULE_Y, INK_W, 1);
    canvas_set_font(canvas, FontPrimary);
    // The title keeps its width up to half the screen; info gives way first
    const int32_t title_min = title ? ink_min(canvas_string_width(canvas, title), INK_W / 2) : 0;
    const int32_t arrows = adjust ? 8 : 0;
    canvas_set_font(canvas, FontSecondary);
    int32_t used = ink_str_right(canvas, INK_W - 2, 10, info, INK_W - 8 - arrows - title_min);
    if(used && adjust) {
        ink_arrow(canvas, INK_W - 2 - used - 7, 3, 3, InkArrowUp);
        ink_arrow(canvas, INK_W - 2 - used - 7, 8, 3, InkArrowDown);
        used += arrows;
    }
    canvas_set_font(canvas, FontPrimary);
    ink_str_fit(canvas, 2, 11, title, INK_W - 4 - used - (used ? 4 : 0));
}

void ink_header(Canvas* canvas, const char* title, const char* info) {
    ink_header_draw(canvas, title, info, false);
}

void ink_header_adjust(Canvas* canvas, const char* title, const char* info) {
    ink_header_draw(canvas, title, info, true);
}

void ink_header_tab(Canvas* canvas, const char* title, const char* tab) {
    if(!tab || !tab[0]) {
        ink_header(canvas, title, NULL);
        return;
    }
    ink_header(canvas, NULL, NULL);
    canvas_set_font(canvas, FontSecondary);
    const int32_t text = ink_min(canvas_string_width(canvas, tab), INK_W / 2);
    // 4 px, the text, 3 px, the 4 px arrow, 3 px
    const int32_t x = INK_W - text - 14;
    // It hangs from the top right corner, so only its left side is round
    canvas_draw_rbox(canvas, x, 0, text + 14, INK_RULE_Y + 1, 3);
    canvas_draw_box(canvas, x + 3, 0, text + 11, INK_RULE_Y + 1);
    canvas_set_color(canvas, ColorWhite);
    ink_str_fit(canvas, x + 4, 10, tab, text);
    ink_arrow(canvas, INK_W - 7, 3, 4, InkArrowRight);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    ink_str_fit(canvas, 2, 11, title, x - 6);
}

void ink_footer(Canvas* canvas, const char* text) {
    if(!text || !text[0]) return;
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_box(canvas, 0, INK_KEYS_Y, INK_W, 1);
    // A width counts the blank column after the last letter, and that one may be off the screen
    const int32_t width = ink_min(canvas_string_width(canvas, text), INK_W + 1);
    ink_str_fit(canvas, INK_W / 2 - width / 2, INK_H - 3, text, width);
}

// The stock buttons' shape: 12 px high, with a sloped side of 3 px away from the screen edge
#define INK_KEY_H     (INK_H - INK_KEYS_Y)
#define INK_KEY_SLOPE (3)
#define INK_KEY_PAD   (13) // both margins, the 4 px arrow and its gap
#define INK_KEY_OK    (12) // the same around the 7 px dot

static void ink_key_slope(Canvas* canvas, int32_t x, int32_t step) {
    for(int32_t i = 0; i < INK_KEY_SLOPE; i++) {
        canvas_draw_line(canvas, x + i * step, INK_H - 1, x + i * step, INK_KEYS_Y + i);
    }
}

// The stock mark of the OK key, 7 px across, with its left side at x
static void ink_key_dot(Canvas* canvas, int32_t x) {
    canvas_draw_circle(canvas, x + 3, INK_H - 7, 3);
    canvas_draw_box(canvas, x + 2, INK_H - 8, 3, 3);
}

static void ink_key_left(Canvas* canvas, const char* text, int32_t width) {
    canvas_draw_box(canvas, 0, INK_KEYS_Y, width + INK_KEY_PAD, INK_KEY_H);
    ink_key_slope(canvas, width + INK_KEY_PAD, 1);
    canvas_set_color(canvas, ColorWhite);
    ink_arrow(canvas, 3, INK_H - 10, 4, InkArrowLeft);
    ink_str_fit(canvas, 10, INK_H - 3, text, width);
    canvas_set_color(canvas, ColorBlack);
}

void ink_keys(Canvas* canvas, const char* left, const char* ok, const char* right) {
    const char* const text[3] = {left, ok, right};
    int32_t width[3] = {0};
    int32_t room = INK_W - 1;
    int32_t count = 0;
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    for(int32_t i = 0; i < 3; i++) {
        if(!text[i] || !text[i][0]) continue;
        width[i] = canvas_string_width(canvas, text[i]);
        // A sloped side and a 1 px gap to the neighbour
        room -= i == 1 ? INK_KEY_OK + 2 * INK_KEY_SLOPE + 2 : INK_KEY_PAD + INK_KEY_SLOPE;
        count++;
    }
    // Short labels keep their width; long ones share what is left. Three labels settle in two passes
    int32_t cap = count ? room / count : 0;
    for(int32_t pass = 0; pass < 2; pass++) {
        int32_t spare = room;
        int32_t cut = 0;
        for(int32_t i = 0; i < 3; i++) {
            spare -= ink_min(width[i], cap);
            cut += width[i] > cap;
        }
        if(cut) cap += spare / cut;
    }
    for(int32_t i = 0; i < 3; i++)
        width[i] = ink_min(width[i], cap);
    if(width[0]) ink_key_left(canvas, left, width[0]);
    if(width[2]) {
        const int32_t x = INK_W - width[2] - INK_KEY_PAD;
        canvas_draw_box(canvas, x, INK_KEYS_Y, width[2] + INK_KEY_PAD, INK_KEY_H);
        ink_key_slope(canvas, x - 1, -1);
        canvas_set_color(canvas, ColorWhite);
        ink_str_fit(canvas, x + 3, INK_H - 3, right, width[2]);
        ink_arrow(canvas, INK_W - 7, INK_H - 10, 4, InkArrowRight);
        canvas_set_color(canvas, ColorBlack);
    }
    if(width[1]) {
        const int32_t box = width[1] + INK_KEY_OK;
        // Centred, but pushed aside by a wide neighbour
        int32_t x = (INK_W - box) / 2;
        const int32_t from = width[0] ? width[0] + INK_KEY_PAD + 2 * INK_KEY_SLOPE + 1 : 3;
        const int32_t to =
            INK_W - (width[2] ? width[2] + INK_KEY_PAD + 2 * INK_KEY_SLOPE + 1 : 3) - box;
        if(x > to) x = to;
        if(x < from) x = from;
        canvas_draw_box(canvas, x, INK_KEYS_Y, box, INK_KEY_H);
        ink_key_slope(canvas, x - 1, -1);
        ink_key_slope(canvas, x + box, 1);
        canvas_set_color(canvas, ColorWhite);
        ink_key_dot(canvas, x + 1);
        ink_str_fit(canvas, x + 11, INK_H - 3, ok, width[1]);
        canvas_set_color(canvas, ColorBlack);
    }
}

void ink_keys_hold(Canvas* canvas, const char* action, float progress) {
    ink_keys_hold_on(canvas, InputKeyRight, action, progress);
}

void ink_keys_hold_on(Canvas* canvas, InputKey key, const char* action, float progress) {
    char text[32];
    snprintf(text, sizeof(text), "Hold: %s", action ? action : "");
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    const int32_t cancel = canvas_string_width(canvas, "Cancel");
    ink_key_left(canvas, "Cancel", cancel);
    const int32_t x = cancel + INK_KEY_PAD + INK_KEY_SLOPE + 2;
    const int32_t width = INK_W - x;
    canvas_draw_frame(canvas, x, INK_KEYS_Y, width, INK_KEY_H);
    // Like on the stock buttons: Right's arrow ends the label, any other mark starts it
    if(key == InputKeyRight) {
        ink_str_fit(canvas, x + 4, INK_H - 3, text, width - 15);
        ink_arrow(canvas, INK_W - 7, INK_H - 10, 4, InkArrowRight);
    } else {
        ink_str_fit(canvas, x + 14, INK_H - 3, text, width - 17);
        if(key == InputKeyOk) ink_key_dot(canvas, x + 4);
        if(key == InputKeyUp) ink_arrow(canvas, x + 4, INK_H - 9, 4, InkArrowUp);
        if(key == InputKeyDown) ink_arrow(canvas, x + 4, INK_H - 9, 4, InkArrowDown);
    }
    // XOR keeps the label readable on both sides of the moving edge
    const int32_t fill = (int32_t)(ink_clamp(progress) * (width - 2));
    canvas_set_color(canvas, ColorXOR);
    if(fill) canvas_draw_box(canvas, x + 1, INK_KEYS_Y + 1, fill, INK_KEY_H - 2);
    canvas_set_color(canvas, ColorBlack);
}

void ink_hold_set(InkHold* hold, bool down, uint32_t now_ms) {
    hold->down = down;
    hold->since = now_ms;
}

float ink_hold_progress(const InkHold* hold, uint32_t now_ms) {
    if(!hold->down) return 0.f;
    // Unsigned, so it stays right when the tick counter wraps
    const uint32_t held = now_ms - hold->since;
    return held >= INK_HOLD_MS ? 1.f : (float)held / INK_HOLD_MS;
}

void ink_list_move(InkList* list, int32_t delta, uint16_t count, uint8_t rows) {
    if(!count || !rows) {
        list->selected = list->offset = 0;
        return;
    }
    // The list may have shrunk since the last call
    int32_t selected = ink_min(list->selected, count - 1);
    selected = (selected + delta % count + count) % count;
    int32_t offset = ink_min(list->offset, count > rows ? count - rows : 0);
    if(selected < offset) offset = selected;
    if(selected >= offset + rows) offset = selected - rows + 1;
    list->selected = selected;
    list->offset = offset;
}

void ink_focus(Canvas* canvas, int32_t x, int32_t y, int32_t width, int32_t height) {
    if(width < 3 || height < 3) return;
    // Parts that don't overlap: a pixel inverted twice is back where it was
    canvas_set_color(canvas, ColorXOR);
    canvas_draw_box(canvas, x + 1, y, width - 2, 1);
    canvas_draw_box(canvas, x, y + 1, width, height - 2);
    canvas_draw_box(canvas, x + 1, y + height - 1, width - 2, 1);
    canvas_set_color(canvas, ColorBlack);
}

void ink_row(
    Canvas* canvas,
    uint8_t slot,
    bool selected,
    InkGlyph glyph,
    const char* label,
    const char* value,
    bool scrollbar) {
    const int32_t y = INK_BODY_Y + slot * INK_ROW_H;
    const int32_t width = scrollbar ? INK_W - 5 : INK_W;
    const int32_t x = glyph == InkGlyphNone ? 4 : 16;
    int32_t right = width - 4;
    canvas_set_color(canvas, ColorBlack);
    if(selected) {
        canvas_draw_rbox(canvas, 0, y, width, INK_ROW_H, 2);
        canvas_set_color(canvas, ColorWhite);
    }
    ink_glyph(canvas, 3, y + 1, glyph);
    canvas_set_font(canvas, FontSecondary);
    const int32_t used = ink_str_right(canvas, right, y + 9, value, (right - x) / 2);
    if(used) right -= used + 4;
    ink_str_fit(canvas, x, y + 9, label, right - x);
    canvas_set_color(canvas, ColorBlack);
}

void ink_scrollbar(Canvas* canvas, const InkList* list, uint16_t count, uint8_t rows) {
    if(count <= rows) return;
    const int32_t height = rows * INK_ROW_H;
    int32_t thumb = height * rows / count;
    if(thumb < 5) thumb = 5;
    canvas_set_color(canvas, ColorBlack);
    for(int32_t i = 0; i < height; i += 2) {
        canvas_draw_dot(canvas, INK_W - 2, INK_BODY_Y + i);
    }
    const int32_t offset = ink_min(list->offset, count - rows);
    const int32_t top = (height - thumb) * offset / (count - rows);
    canvas_draw_box(canvas, INK_W - 3, INK_BODY_Y + top, 3, thumb);
}

void ink_fact(
    Canvas* canvas,
    int32_t x,
    int32_t base,
    int32_t width,
    const char* label,
    const char* value) {
    canvas_set_font(canvas, FontSecondary);
    // The value matters more than its label, so it may take three quarters
    const int32_t used = ink_str_right(canvas, x + width, base, value, width * 3 / 4);
    ink_str_fit(canvas, x, base, label, width - used - 3);
}

void ink_reading(Canvas* canvas, int32_t base, const char* value, const char* unit) {
    if(!value) return;
    const int32_t room = INK_W - 4;
    canvas_set_font(canvas, FontSecondary);
    int32_t unit_width = (unit && unit[0]) ? canvas_string_width(canvas, unit) + 4 : 0;
    // A long unit gives way first, but never disappears
    const int32_t unit_min = ink_min(unit_width, 24);
    canvas_set_font(canvas, FontBigNumbers);
    int32_t value_width = canvas_string_width(canvas, value);
    if(value_width > room - unit_min) {
        // Losing digits off the edge would show a different number
        canvas_set_font(canvas, FontPrimary);
        value_width = ink_min(canvas_string_width(canvas, value), room - unit_min);
    }
    unit_width = ink_min(unit_width, room - value_width);
    const int32_t x = (INK_W - value_width - unit_width) / 2;
    ink_str_fit(canvas, x, base, value, value_width);
    canvas_set_font(canvas, FontSecondary);
    ink_str_fit(canvas, x + value_width + 4, base, unit, unit_width - 4);
}

void ink_gauge(Canvas* canvas, int32_t x, int32_t y, int32_t width, float level, float mark) {
    canvas_draw_rframe(canvas, x, y, width, 7, 2);
    const int32_t fill = (int32_t)(ink_clamp(level) * (width - 4));
    if(fill) canvas_draw_box(canvas, x + 2, y + 2, fill, 3);
    if(mark >= 0.f) {
        const int32_t at = x + 2 + (int32_t)(ink_clamp(mark) * (width - 5));
        ink_arrow(canvas, at - 2, y - 4, 3, InkArrowDown);
    }
}

void ink_busy(Canvas* canvas, int32_t x, int32_t y, int32_t width, uint32_t phase) {
    canvas_draw_rframe(canvas, x, y, width, 7, 2);
    const int32_t inner = width - 4;
    // Stripes of 6 px every 12, cut at both ends of the frame
    for(int32_t i = (int32_t)(phase % 12) - 12; i < inner; i += 12) {
        const int32_t from = i < 0 ? 0 : i;
        const int32_t to = ink_min(i + 6, inner);
        if(to > from) canvas_draw_box(canvas, x + 2 + from, y + 2, to - from, 3);
    }
}

void ink_verdict_text(
    Canvas* canvas,
    int32_t x,
    int32_t width,
    const char* title,
    const char* line1,
    const char* line2) {
    canvas_set_font(canvas, FontPrimary);
    ink_str_fit(canvas, x, 26, title, width);
    canvas_set_font(canvas, FontSecondary);
    ink_str_fit(canvas, x, 37, line1, width);
    ink_str_fit(canvas, x, 47, line2, width);
}

void ink_verdict(
    Canvas* canvas,
    InkGlyph glyph,
    const char* title,
    const char* line1,
    const char* line2) {
    // Not known yet is an outline, a decided outcome is solid
    if(glyph == InkGlyphUnknown) {
        canvas_draw_circle(canvas, 11, 32, 9);
        ink_glyph(canvas, 7, 28, glyph);
    } else if(glyph != InkGlyphNone) {
        canvas_draw_disc(canvas, 11, 32, 9);
        canvas_set_color(canvas, ColorWhite);
        ink_glyph(canvas, 7, 28, glyph);
        canvas_set_color(canvas, ColorBlack);
    }
    ink_verdict_text(canvas, 27, INK_W - 28, title, line1, line2);
}

int32_t ink_check(Canvas* canvas, int32_t x, int32_t base, InkGlyph glyph, const char* label) {
    canvas_set_font(canvas, FontSecondary);
    ink_glyph(canvas, x, base - 8, glyph);
    ink_str_fit(canvas, x + 11, base, label, INK_W - x - 12);
    return ink_min(x + 11 + canvas_string_width(canvas, label), INK_W);
}

int32_t ink_sheet(Canvas* canvas, int32_t width, int32_t height) {
    const int32_t x = (INK_W - width) / 2;
    const int32_t y = (INK_H - height) / 2;
    canvas_set_color(canvas, ColorWhite);
    for(int32_t row = 0; row < INK_H; row++) {
        for(int32_t col = row & 1; col < INK_W; col += 2)
            canvas_draw_dot(canvas, col, row);
    }
    canvas_draw_rbox(canvas, x - 2, y - 2, width + 4, height + 4, 4);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_rframe(canvas, x, y, width, height, 3);
    canvas_draw_rframe(canvas, x - 1, y - 1, width + 2, height + 2, 4);
    return y;
}

#define INK_PINS (18)

static const char ink_pin_names[INK_PINS][4] = {
    "5V",
    "A7",
    "A6",
    "A4",
    "B3",
    "B2",
    "C3",
    "GND",
    "3V3",
    "SWC",
    "GND",
    "SIO",
    "TX",
    "RX",
    "C1",
    "C0",
    "1W",
    "GND"};

static bool ink_pin_ok(uint8_t pin) {
    return pin >= 1 && pin <= INK_PINS;
}

void ink_wire(Canvas* canvas, const InkWire* wires, uint8_t count, uint8_t selected, bool flipped) {
    if(selected >= count) return;
    const InkWire* wire = &wires[selected];
    if(!ink_pin_ok(wire->pin)) return;
    char text[4];

    snprintf(text, sizeof(text), "%u", wire->pin);
    canvas_set_font(canvas, FontBigNumbers);
    canvas_draw_str(canvas, 3, 31, text);
    const int32_t name_x = 3 + canvas_string_width(canvas, text) + 4;
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, name_x, 31, ink_pin_names[wire->pin - 1]);
    canvas_draw_line(canvas, 58, 26, 68, 26);
    ink_arrow(canvas, 69, 23, 4, InkArrowRight);
    ink_str_fit(canvas, 78, 31, wire->to, INK_W - 79);

    // The header with the screen facing you: 1 to 8, the gap, 9 to 18. Turned round for the
    // left hand, the same pins run the other way
    const int32_t split = flipped ? INK_PINS - 8 : 8; // pins left of the gap
    const int32_t gap = 5 + split * 6;
    canvas_draw_frame(canvas, 2, 40, gap - 2, 10);
    canvas_draw_frame(canvas, gap + 10, 40, 116 - gap, 10);
    for(uint8_t pin = 1; pin <= INK_PINS; pin++) {
        const uint8_t place = flipped ? INK_PINS - pin : pin - 1;
        const int32_t x = 4 + place * 6 + (place >= split ? 13 : 0);
        const InkWire* used = NULL;
        for(uint8_t i = 0; i < count && !used; i++) {
            if(wires[i].pin == pin) used = &wires[i];
        }
        if(!used) {
            canvas_draw_dot(canvas, x + 2, 44);
        } else if(used->optional) {
            for(int32_t i = 0; i < 30; i += 2)
                canvas_draw_dot(canvas, x + i % 5, 42 + i / 5);
        } else {
            canvas_draw_box(canvas, x, 42, 5, 6);
        }
        if(pin == wire->pin) ink_arrow(canvas, x, 36, 3, InkArrowDown);
    }
}

void ink_wire_all(Canvas* canvas, const InkWire* wires, uint8_t count) {
    for(uint8_t i = 0; i < count && i < 8; i++) {
        const int32_t x = i < 4 ? 2 : 66;
        const int32_t base = 23 + (i % 4) * 9;
        if(!ink_pin_ok(wires[i].pin)) continue;
        char text[20];
        canvas_set_font(canvas, FontSecondary);
        snprintf(text, sizeof(text), "%u", wires[i].pin);
        ink_str_right(canvas, x + 11, base, text, 11);
        const char* to = wires[i].to ? wires[i].to : "";
        snprintf(text, sizeof(text), wires[i].optional ? "(%s)" : "%s", to);
        ink_str_fit(canvas, x + 16, base, text, 44);
    }
}

void ink_trace(Canvas* canvas, int32_t y, int32_t height, const float* samples, size_t count) {
    if(count > INK_W / 2) {
        samples += count - INK_W / 2;
        count = INK_W / 2;
    }
    for(int32_t i = 0; i < (int32_t)count; i++) {
        const int32_t bar = 1 + (int32_t)(ink_clamp(samples[i]) * (height - 1));
        canvas_draw_box(canvas, INK_W - 2 * ((int32_t)count - i), y + height - bar, 2, bar);
    }
}

void ink_glyph(Canvas* canvas, int32_t x, int32_t y, InkGlyph glyph) {
    switch(glyph) {
    case InkGlyphCheck:
        for(int32_t i = 0; i < 2; i++) {
            canvas_draw_line(canvas, x, y + 4 + i, x + 3, y + 7 + i);
            canvas_draw_line(canvas, x + 3, y + 7 + i, x + 8, y + 2 + i);
        }
        break;
    case InkGlyphCross:
        for(int32_t i = 0; i < 2; i++) {
            canvas_draw_line(canvas, x + i, y + 1, x + 7 + i, y + 8);
            canvas_draw_line(canvas, x + 7 + i, y + 1, x + i, y + 8);
        }
        break;
    case InkGlyphUnknown:
        canvas_draw_line(canvas, x + 3, y, x + 5, y);
        canvas_draw_box(canvas, x + 1, y + 1, 2, 2);
        canvas_draw_box(canvas, x + 6, y + 1, 2, 2);
        canvas_draw_line(canvas, x + 5, y + 3, x + 6, y + 3);
        canvas_draw_box(canvas, x + 4, y + 4, 2, 2);
        canvas_draw_box(canvas, x + 4, y + 7, 2, 2);
        break;
    case InkGlyphFile:
        canvas_draw_frame(canvas, x + 1, y, 7, 9);
        canvas_draw_line(canvas, x + 3, y + 3, x + 5, y + 3);
        canvas_draw_line(canvas, x + 3, y + 5, x + 5, y + 5);
        break;
    case InkGlyphFolder:
        canvas_draw_line(canvas, x, y + 1, x + 3, y + 1);
        canvas_draw_frame(canvas, x, y + 2, 9, 6);
        break;
    case InkGlyphLock:
        canvas_draw_rframe(canvas, x + 2, y, 5, 6, 1);
        canvas_draw_box(canvas, x + 1, y + 4, 7, 5);
        break;
    case InkGlyphNone:
    default:
        break;
    }
}

/*
Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/
