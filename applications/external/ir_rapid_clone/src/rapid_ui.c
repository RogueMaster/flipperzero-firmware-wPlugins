#include "rapid_ui.h"
#include "ir_rapid_clone_icons.h"
#include <gui/elements.h>
#include <stdio.h>
#include <string.h>

static const Icon* const preset_icons[] =
    {&I_Tv_12x10, &I_Ac_12x10, &I_Projector_12x10, &I_Custom_12x10};

void rapid_menu_draw(Canvas* canvas, void* model) {
    const RapidMenuModel* menu = model;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_icon(canvas, 0, 0, &I_Badge_43x64);
    const size_t first = (menu->selected / 4) * 4;
    for(size_t row = 0; row < 4 && first + row < rapid_preset_count; ++row) {
        const size_t index = first + row;
        const RapidPreset* preset = &rapid_presets[index];
        int y = row * 16;
        if(index == menu->selected) {
            canvas_draw_box(canvas, 43, y, 85, 16);
            canvas_set_color(canvas, ColorWhite);
        }
        const Icon* icon = index < COUNT_OF(preset_icons) ? preset_icons[index] : &I_Custom_12x10;
        canvas_draw_icon(canvas, 48, y + 3, icon);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str(canvas, 64, y + 11, preset->title);
        char count[8];
        snprintf(count, sizeof(count), "%u", (unsigned)preset->count);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 124, y + 11, AlignRight, AlignBottom, count);
        canvas_set_color(canvas, ColorBlack);
    }
}

// Vertical 5x7 columns, bit 0 at the top. Double pixels keep key names legible at arm's length.
static const uint8_t key_font[][5] = {
    {0x3E, 0x51, 0x49, 0x45, 0x3E}, // 0
    {0x00, 0x42, 0x7F, 0x40, 0x00}, {0x62, 0x51, 0x49, 0x49, 0x46},
    {0x22, 0x41, 0x49, 0x49, 0x36}, {0x18, 0x14, 0x12, 0x7F, 0x10},
    {0x27, 0x45, 0x45, 0x45, 0x39}, {0x3E, 0x49, 0x49, 0x49, 0x32},
    {0x01, 0x71, 0x09, 0x05, 0x03}, {0x36, 0x49, 0x49, 0x49, 0x36},
    {0x26, 0x49, 0x49, 0x49, 0x3E}, {0x7E, 0x09, 0x09, 0x09, 0x7E}, // A
    {0x7F, 0x49, 0x49, 0x49, 0x36}, {0x3E, 0x41, 0x41, 0x41, 0x22},
    {0x7F, 0x41, 0x41, 0x41, 0x3E}, {0x7F, 0x49, 0x49, 0x49, 0x41},
    {0x7F, 0x09, 0x09, 0x09, 0x01}, {0x3E, 0x41, 0x49, 0x49, 0x7A},
    {0x7F, 0x08, 0x08, 0x08, 0x7F}, {0x41, 0x41, 0x7F, 0x41, 0x41},
    {0x20, 0x40, 0x41, 0x3F, 0x01}, {0x7F, 0x08, 0x14, 0x22, 0x41},
    {0x7F, 0x40, 0x40, 0x40, 0x40}, {0x7F, 0x02, 0x0C, 0x02, 0x7F},
    {0x7F, 0x04, 0x08, 0x10, 0x7F}, {0x3E, 0x41, 0x41, 0x41, 0x3E}, // O
    {0x7F, 0x09, 0x09, 0x09, 0x06}, {0x3E, 0x41, 0x51, 0x21, 0x5E},
    {0x7F, 0x09, 0x19, 0x29, 0x46}, {0x26, 0x49, 0x49, 0x49, 0x32},
    {0x01, 0x01, 0x7F, 0x01, 0x01}, {0x3F, 0x40, 0x40, 0x40, 0x3F},
    {0x1F, 0x20, 0x40, 0x20, 0x1F}, {0x7F, 0x20, 0x18, 0x20, 0x7F},
    {0x63, 0x14, 0x08, 0x14, 0x63}, {0x03, 0x04, 0x78, 0x04, 0x03},
    {0x61, 0x51, 0x49, 0x45, 0x43}, {0x40, 0x40, 0x40, 0x40, 0x40}, // _
};

static void draw_key(Canvas* canvas, const char* key) {
    static const char alphabet[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ_";
    _Static_assert(COUNT_OF(key_font) == sizeof(alphabet) - 1, "Missing key glyph");
    size_t length = strlen(key);
    if(length > 10 || strspn(key, alphabet) != length) {
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 30, AlignCenter, AlignCenter, key);
        return;
    }
    int x = 65 - (int)length * 6;
    for(; *key; ++key, x += 12) {
        const uint8_t* glyph = key_font[strchr(alphabet, *key) - alphabet];
        for(int col = 0; col < 5; ++col) {
            for(int row = 0; row < 7; ++row) {
                if(glyph[col] & (1U << row)) {
                    canvas_draw_box(canvas, x + 2 * col, 23 + 2 * row, 2, 2);
                }
            }
        }
    }
}

static void draw_progress(Canvas* canvas, const RapidCaptureModel* capture) {
    const size_t count = capture->preset->count;
    for(size_t i = 0; i < count; ++i) {
        const int x = 2 + (126 * i) / count;
        const int end = (126 * (i + 1)) / count;
        const int width = end - x;
        if(capture->recorded[i]) {
            canvas_draw_box(canvas, x, 15, width, 4);
        } else if(i < capture->step) {
            canvas_draw_line(canvas, x, 17, x + width - 1, 17);
        } else {
            canvas_draw_frame(canvas, x, 15, width, 4);
        }
        if(i == capture->step) canvas_draw_box(canvas, x, 20, width, 1);
    }
}

void rapid_capture_draw(Canvas* canvas, void* model) {
    const RapidCaptureModel* capture = model;
    char text[20];
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, 0, 0, 128, 13);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_icon(canvas, 2, 1, &I_Skull_10x10);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 16, 10, capture->preset->tag);
    const int left = 16 + canvas_string_width(canvas, capture->preset->tag);
    snprintf(
        text, sizeof(text), "%u/%u", (unsigned)capture->step + 1, (unsigned)capture->preset->count);
    canvas_draw_str_aligned(canvas, 125, 10, AlignRight, AlignBottom, text);
    const int right = 125 - canvas_string_width(canvas, text);
    snprintf(text, sizeof(text), "%u learned", (unsigned)capture->learned);
    if(canvas_string_width(canvas, text) + 8 > right - left) {
        snprintf(
            text,
            sizeof(text),
            "%u key%s",
            (unsigned)capture->learned,
            capture->learned == 1 ? "" : "s");
    }
    canvas_draw_str_aligned(canvas, (left + right) / 2, 10, AlignCenter, AlignBottom, text);
    canvas_set_color(canvas, ColorBlack);
    draw_progress(canvas, capture);
    draw_key(canvas, capture->preset->buttons[capture->step]);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, 48, AlignCenter, AlignBottom, capture->status);
    if(capture->step > 0) elements_button_left(canvas, "Prev");
    elements_button_center(canvas, "Save");
    elements_button_right(canvas, "Skip");
}
