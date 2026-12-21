/*
 * License for the upstream App Grid code adapted in this style:
 *
 * MIT License
 *
 * Copyright (c) 2026 Yunheng Liu
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */
/**
 * @file compact_app_grid.c
 * App Grid Compact menu style adapted for/by RogueMaster.
 * Layout adapted from App Grid (Kookiejarz / Yunheng Liu, MIT).
 */
#include "menu_style_helpers.h"
/*
 * 10 x 10 bitmap drawing adapted from App Grid (Kookiejarz / Yunheng Liu, MIT).
 * The menu supplies animated assets rather than an index of decoded FAP icons.
 */

// These are in-tree RM plugins, built with the same IconAnimation layout as RM.
#include "../../services/gui/icon_animation_i.h"
#include <gui/canvas.h>
#include <gui/modules/menu.h>
#include <toolbox/compress.h>
#include <string.h>

#define APP_GRID_ICON_SIDE         10U
#define APP_GRID_ICON_BYTES        20U
#define APP_GRID_ICON_DECODE_BYTES (128U * 64U / 8U)

static inline size_t app_grid_icon_frame_bytes(uint32_t width, uint32_t height) {
    return ((width + 7) / 8) * height;
}

// A single decoder per draw, sized to the largest visible bitmap, not the screen.
static inline CompressIcon*
    app_grid_icon_decoder(const MenuModel* model, size_t first, size_t count) {
    size_t bytes = APP_GRID_ICON_BYTES;
    for(size_t i = 0; i < count; i++) {
        const IconAnimation* animation = model->items[first + i].icon;
        const size_t frame_bytes = app_grid_icon_frame_bytes(
            icon_animation_get_width(animation), icon_animation_get_height(animation));
        if(frame_bytes > bytes && frame_bytes <= APP_GRID_ICON_DECODE_BYTES) bytes = frame_bytes;
    }
    return compress_icon_alloc(bytes);
}

static inline void app_grid_icon_normalize(
    uint8_t icon[APP_GRID_ICON_BYTES],
    const uint8_t* source,
    uint32_t src_w,
    uint32_t src_h) {
    // FAP icons already use App Grid's 10 x 10 packing.
    if(source && src_w == APP_GRID_ICON_SIDE && src_h == APP_GRID_ICON_SIDE) {
        memcpy(icon, source, APP_GRID_ICON_BYTES);
        for(size_t row = 0; row < APP_GRID_ICON_SIDE; row++)
            icon[row * 2 + 1] &= 3U;
        return;
    }
    memset(icon, 0, APP_GRID_ICON_BYTES);
    if(!src_w || !src_h || !source) return;

    uint32_t dst_w = src_w;
    uint32_t dst_h = src_h;
    if(src_w > APP_GRID_ICON_SIDE || src_h > APP_GRID_ICON_SIDE) {
        if(src_w >= src_h) {
            dst_w = APP_GRID_ICON_SIDE;
            dst_h = src_h * APP_GRID_ICON_SIDE / src_w;
            if(!dst_h) dst_h = 1;
        } else {
            dst_w = src_w * APP_GRID_ICON_SIDE / src_h;
            dst_h = APP_GRID_ICON_SIDE;
            if(!dst_w) dst_w = 1;
        }
    }

    const uint32_t left = (APP_GRID_ICON_SIDE - dst_w) / 2;
    const uint32_t top = (APP_GRID_ICON_SIDE - dst_h) / 2;
    const uint32_t stride = (src_w + 7) / 8;
    uint8_t sample_x[APP_GRID_ICON_SIDE];
    for(uint32_t col = 0; col < dst_w; col++) {
        sample_x[col] = (2 * col + 1) * src_w / (2 * dst_w);
    }
    for(uint32_t row = 0; row < dst_h; row++) {
        const uint32_t sy = (2 * row + 1) * src_h / (2 * dst_h);
        const uint8_t* source_row = source + sy * stride;
        for(uint32_t col = 0; col < dst_w; col++) {
            const uint32_t sx = sample_x[col];
            if(source_row[sx / 8] >> (sx % 8) & 1U) {
                const uint32_t x = left + col;
                icon[(top + row) * 2 + x / 8] |= 1U << (x % 8);
            }
        }
    }
}

// Same packed bitmap and integer-scale pixel drawing as standalone App Grid.
static inline void app_grid_icon_draw_bitmap(
    Canvas* canvas,
    const uint8_t icon[APP_GRID_ICON_BYTES],
    int32_t x,
    int32_t y,
    int32_t scale) {
    for(int32_t row = 0; row < 10; row++) {
        for(int32_t col = 0; col < 10; col++) {
            if(!(icon[row * 2 + col / 8] >> (col % 8) & 1U)) continue;
            canvas_draw_box(canvas, x + col * scale, y + row * scale, scale, scale);
        }
    }
}

static inline void app_grid_icon_draw(
    Canvas* canvas,
    CompressIcon* decoder,
    IconAnimation* animation,
    int32_t x,
    int32_t y,
    int32_t scale) {
    const uint32_t width = icon_animation_get_width(animation);
    const uint32_t height = icon_animation_get_height(animation);
    if(!width || !height || app_grid_icon_frame_bytes(width, height) > APP_GRID_ICON_DECODE_BYTES)
        return;

    uint8_t* source;
    const uint8_t* frame = icon_get_frame_data(animation->icon, animation->frame);
    compress_icon_decode(decoder, frame, &source);
    uint8_t icon[APP_GRID_ICON_BYTES];
    app_grid_icon_normalize(icon, source, width, height);
    app_grid_icon_draw_bitmap(canvas, icon, x, y, scale);
}

#define COMPACT_GRID_COLS 9
#define COMPACT_GRID_ROWS 4
#define COMPACT_GRID_TOP  12
#define COMPACT_GRID_STEP 13
#define COMPACT_GRID_CELL 12

static size_t compact_grid_rows(size_t count) {
    return count ? (count - 1) / COMPACT_GRID_COLS + 1 : 0;
}

static size_t compact_grid_top(const MenuModel* model, size_t rows) {
    const size_t row = model->position / COMPACT_GRID_COLS;
    const size_t last_top = rows > COMPACT_GRID_ROWS ? rows - COMPACT_GRID_ROWS : 0;
    size_t top = MIN(model->offset, last_top);
    if(row < top) {
        top = row;
    } else if(row - top >= COMPACT_GRID_ROWS) {
        top = row - COMPACT_GRID_ROWS + 1;
    }
    return top;
}

static void compact_grid_draw_cell(
    Canvas* canvas,
    CompressIcon* decoder,
    const MenuItem* item,
    int32_t x,
    int32_t y,
    bool selected) {
    if(selected) {
        canvas_draw_rbox(canvas, x, y, COMPACT_GRID_CELL, COMPACT_GRID_CELL, 1);
        canvas_set_color(canvas, ColorWhite);
    }

    app_grid_icon_draw(canvas, decoder, item->icon, x + 1, y + 1, 1);

    if(selected) canvas_set_color(canvas, ColorBlack);
}

static void compact_grid_draw(Canvas* canvas, MenuModel* model) {
    if(!model->count) return;
    const size_t rows = compact_grid_rows(model->count);
    const size_t top = compact_grid_top(model, rows);
    model->offset = top;

    char counter[24];
    snprintf(counter, sizeof(counter), "%zu/%zu", model->position + 1, model->count);
    canvas_set_font(canvas, FontSecondary);
    const size_t tag_width = MIN((size_t)canvas_string_width(canvas, counter) + 7, 62u);
    const int32_t tag_x = 128 - (int32_t)tag_width;
    canvas_draw_rbox(canvas, tag_x, 1, tag_width, 11, 2);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_str_aligned(canvas, 125, 10, AlignRight, AlignBottom, counter);
    canvas_set_color(canvas, ColorBlack);

    canvas_set_font(canvas, FontPrimary);
    menu_style_text_line(
        canvas,
        1,
        10,
        tag_x - 2,
        menu_style_label(&model->items[model->position], false),
        menu_style_scroll(model, true),
        true,
        false);

    const size_t first = top * COMPACT_GRID_COLS;
    const size_t visible =
        MIN(model->count - first, (size_t)(COMPACT_GRID_COLS * COMPACT_GRID_ROWS));
    CompressIcon* decoder = app_grid_icon_decoder(model, first, visible);
    for(size_t cell = 0; cell < visible; cell++) {
        const size_t item = first + cell;
        const int32_t x = (int32_t)(cell % COMPACT_GRID_COLS) * COMPACT_GRID_STEP;
        const int32_t y =
            COMPACT_GRID_TOP + (int32_t)(cell / COMPACT_GRID_COLS) * COMPACT_GRID_CELL;
        compact_grid_draw_cell(
            canvas, decoder, &model->items[item], x, y, item == model->position);
    }

    compress_icon_free(decoder);

    if(rows > COMPACT_GRID_ROWS) {
        const size_t track = COMPACT_GRID_ROWS * COMPACT_GRID_CELL - 1;
        const size_t thumb = MAX(5u, track * COMPACT_GRID_ROWS / rows);
        const size_t offset = (track - thumb) * top / (rows - COMPACT_GRID_ROWS);
        for(size_t y = 0; y < track; y += 2) {
            canvas_draw_dot(canvas, 125, COMPACT_GRID_TOP + y);
        }
        canvas_draw_box(canvas, 124, COMPACT_GRID_TOP + offset, 3, thumb);
    }
}

static size_t compact_grid_navigate(MenuModel* model, InputKey key) {
    if(!model->count) return 0;
    if(key != InputKeyUp && key != InputKeyDown) return menu_style_navigate_wrap(model, key);

    const size_t rows = compact_grid_rows(model->count);
    const size_t row = model->position / COMPACT_GRID_COLS;
    const size_t col = model->position % COMPACT_GRID_COLS;
    const size_t target_row = key == InputKeyUp ? (row ? row - 1 : rows - 1) : (row + 1) % rows;
    const size_t first = target_row * COMPACT_GRID_COLS;
    const size_t width = MIN(model->count - first, (size_t)COMPACT_GRID_COLS);
    return first + MIN(col, width - 1);
}

static const MenuStylePlugin menu_style_compact_app_grid = {
    .draw = compact_grid_draw,
    .navigate = compact_grid_navigate,
};

MENU_STYLE_PLUGIN(menu_style_compact_app_grid, menu_style_compact_app_grid_ep)
