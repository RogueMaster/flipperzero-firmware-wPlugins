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
 * @file app_grid_shelf.c
 * App Grid Shelf menu style adapted for/by RogueMaster.
 * Layout adapted from App Grid (Kookiejarz / Yunheng Liu, MIT).
 *
 * The plugin groups the stock RM menu by its existing paths.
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

/*
 * App Grid Shelf, native RM catalog adapter. No firmware exports are added.
 * The Loader passes an opaque launch context. Only inspect the verified stock
 * c164941f layout; unknown firmware falls back to the original flat shelves.
 */

#include <furi_hal_version.h>
#include <toolbox/version.h>
#include <m-list.h>
#include <string.h>

#define SHELF_RM_REV         "c164941f15c7398edb42737be626983362254900"
#define SHELF_MAX_ITEMS      1025U
#define SHELF_MAX_CATEGORIES 48U

typedef struct {
    const char* name;
    const Icon* icon;
    const char* path;
    bool icon_owned;
} ShelfRmMenuApp;

// Matches MenuAppList, MenuApp and the LoaderMenuApp prefix in stock RM.
LIST_DEF(ShelfRmMenuAppList, ShelfRmMenuApp, M_POD_OPLIST)

typedef struct {
    void* loader_menu;
    Menu* primary_menu;
    View* game_view;
    void* style_manager;
    void* settings_menu;
    ShelfRmMenuAppList_t apps_list;
    char** game_paths;
    size_t game_path_count;
} ShelfRmMenuContext;

typedef struct {
    const char* name; // Borrowed; never freed or written by the style.
    uint16_t length;
} ShelfCategory;

typedef struct {
    uint16_t order[SHELF_MAX_ITEMS];
    uint8_t category[SHELF_MAX_ITEMS];
    ShelfCategory names[SHELF_MAX_CATEGORIES];
    size_t item_count;
    size_t name_count;
    const void* owner;
    bool supported;
} ShelfCatalog;

static ShelfCatalog shelf_catalog;

#define SHELF_CATEGORY(name) ((ShelfCategory){name, sizeof(name) - 1})

static bool shelf_matches_revision(const char* hash) {
    if(!hash) return false;
    size_t len = strcspn(hash, "-");
    return len >= 7 && len <= sizeof(SHELF_RM_REV) - 1 && !strncmp(hash, SHELF_RM_REV, len);
}

static void shelf_catalog_init(void) {
    memset(&shelf_catalog, 0, sizeof(shelf_catalog));
    const Version* version = furi_hal_version_get_firmware_version();
    if(version) shelf_catalog.supported = shelf_matches_revision(version_get_githash(version));
}

static unsigned char shelf_fold(unsigned char c) {
    return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c;
}

static int shelf_category_compare(ShelfCategory a, ShelfCategory b) {
    for(size_t i = 0; i < a.length && i < b.length; i++) {
        const int cmp = shelf_fold(a.name[i]) - shelf_fold(b.name[i]);
        if(cmp) return cmp;
    }
    return (a.length > b.length) - (a.length < b.length);
}

static ShelfCategory shelf_category_for_path(const char* path, bool game) {
    if(!path) return game ? SHELF_CATEGORY("Games") : SHELF_CATEGORY("Firmware");
    if(strncmp(path, "/ext/apps/", 10) && strncmp(path, "/any/apps/", 10)) {
        return game ? SHELF_CATEGORY("Games") : SHELF_CATEGORY("Other");
    }

    const char* start = path + 10;
    const char* end = strchr(start, '/');
    if(game && end && end - start == 5 &&
       !shelf_category_compare((ShelfCategory){start, 5}, SHELF_CATEGORY("Games"))) {
        start = end + 1;
        end = strchr(start, '/');
    } else if(
        game && end && end - start == 4 &&
        !shelf_category_compare((ShelfCategory){start, 4}, SHELF_CATEGORY("GPIO"))) {
        const char* child_end = strchr(end + 1, '/');
        if(child_end && child_end != end + 1) {
            start = end + 1;
            end = child_end;
        }
    }

    if(end && end > start && end - start <= UINT16_MAX) {
        return (ShelfCategory){start, (uint16_t)(end - start)};
    }
    return game ? SHELF_CATEGORY("Games") : SHELF_CATEGORY("Other");
}

static uint8_t shelf_category_id(ShelfCategory category) {
    // Slot zero is the bounded-cache fallback.
    for(size_t i = 0; i < shelf_catalog.name_count; i++) {
        if(!shelf_category_compare(shelf_catalog.names[i], category)) return (uint8_t)i;
    }
    if(shelf_catalog.name_count == SHELF_MAX_CATEGORIES) return 0;
    const size_t i = shelf_catalog.name_count++;
    shelf_catalog.names[i] = category;
    return (uint8_t)i;
}

static void shelf_catalog_insert(size_t position, uint8_t id) {
    shelf_catalog.category[position] = id;

    size_t low = 0, high = shelf_catalog.item_count;
    while(low < high) {
        const size_t mid = low + (high - low) / 2;
        const uint8_t old = shelf_catalog.category[shelf_catalog.order[mid]];
        if(shelf_category_compare(shelf_catalog.names[old], shelf_catalog.names[id]) <= 0) {
            low = mid + 1;
        } else {
            high = mid;
        }
    }
    if(low < shelf_catalog.item_count) {
        memmove(
            &shelf_catalog.order[low + 1],
            &shelf_catalog.order[low],
            (shelf_catalog.item_count - low) * sizeof(shelf_catalog.order[0]));
    }
    shelf_catalog.order[low] = (uint16_t)position;
    shelf_catalog.item_count++;
}

static void shelf_catalog_append(size_t position, ShelfCategory category) {
    shelf_catalog_insert(position, shelf_category_id(category));
}

static bool shelf_catalog_update(const MenuModel* model) {
    if(!shelf_catalog.supported || !model->count || model->count > SHELF_MAX_ITEMS) return false;

    const void* owner = NULL;
    for(size_t i = 0; i < model->count; i++) {
        const MenuItem* item = &model->items[i];
        // Real apps have small launch indices; synthetic entries use high sentinel indices.
        if(item->callback && item->callback_context && item->index < 65535U) {
            owner = item->callback_context;
            break;
        }
    }
    if(!owner) return false;

    if(owner != shelf_catalog.owner || model->count < shelf_catalog.item_count) {
        shelf_catalog.owner = owner;
        shelf_catalog.item_count = 0;
        shelf_catalog.name_count = 1;
        shelf_catalog.names[0] = SHELF_CATEGORY("Other");
    }
    if(shelf_catalog.item_count == model->count) return true;

    ShelfRmMenuContext context;
    memcpy(&context, owner, sizeof(context));
    if(!context.primary_menu || context.game_path_count >= SHELF_MAX_ITEMS) return false;
    if(context.game_paths) {
        // The game path list is immutable while the menu is open. Do not read
        // apps_list here: the Loader's paged appends update it separately.
        for(size_t i = shelf_catalog.item_count; i < model->count; i++) {
            const MenuItem* item = &model->items[i];
            const char* path = item->callback_context == owner &&
                                       item->index < context.game_path_count ?
                                   context.game_paths[item->index] :
                                   NULL;
            shelf_catalog_append(i, shelf_category_for_path(path, true));
        }
    } else {
        // M-LIB's list iterates newest first, while Loader launch indices start
        // at the oldest entry. Walk both backwards to preserve exact identity.
        ShelfRmMenuAppList_it_t iterator;
        ShelfRmMenuAppList_it(iterator, context.apps_list);
        size_t remaining = ShelfRmMenuAppList_size(context.apps_list);
        for(size_t i = model->count; i-- > 0;) {
            const MenuItem* item = &model->items[i];
            ShelfCategory category = SHELF_CATEGORY("Menu");
            if(item->callback_context == owner && item->index < 65535U) {
                while(remaining && remaining - 1 > item->index) {
                    ShelfRmMenuAppList_next(iterator);
                    remaining--;
                }
                if(remaining && remaining - 1 == item->index) {
                    ShelfRmMenuApp app;
                    memcpy(&app, ShelfRmMenuAppList_cref(iterator), sizeof(app));
                    // Verify the exact label pointer borrowed by the stock Loader.
                    if(app.name == item->label)
                        category = shelf_category_for_path(app.path, false);
                }
            }
            shelf_catalog.category[i] = shelf_category_id(category);
        }

        shelf_catalog.item_count = 0;
        for(size_t i = 0; i < model->count; i++) {
            shelf_catalog_insert(i, shelf_catalog.category[i]);
        }
    }
    return true;
}

#define SHELF_ITEMS       5
#define SHELF_LARGE_PITCH 24
#define SHELF_SMALL_PITCH 12

typedef struct {
    size_t first;
    size_t end;
} AppGridShelfRow;

typedef struct {
    bool grouped;
    AppGridShelfRow previous;
    AppGridShelfRow current;
    AppGridShelfRow next;
    size_t selection;
    size_t index;
    size_t total;
    size_t last;
} AppGridShelfPage;

static AppGridShelfPage app_grid_shelf_page(const MenuModel* model) {
    AppGridShelfPage page = {.selection = model->position};
    page.grouped = shelf_catalog_update(model);
    if(!page.grouped) {
        page.index = model->position / SHELF_ITEMS;
        page.total = (model->count - 1) / SHELF_ITEMS + 1;
        page.current.first = page.index * SHELF_ITEMS;
        page.current.end = MIN(page.current.first + SHELF_ITEMS, model->count);
        if(page.index) {
            page.previous =
                (AppGridShelfRow){page.current.first - SHELF_ITEMS, page.current.first};
        }
        if(page.current.end < model->count) {
            page.next = (AppGridShelfRow){
                page.current.end, MIN(page.current.end + SHELF_ITEMS, model->count)};
        }
        page.last = (page.total - 1) * SHELF_ITEMS;
        return page;
    }

    for(size_t i = 0; i < model->count; i++) {
        if(shelf_catalog.order[i] == model->position) {
            page.selection = i;
            break;
        }
    }

    AppGridShelfRow previous = {0};
    for(size_t first = 0; first < model->count;) {
        const size_t limit = MIN(first + SHELF_ITEMS, model->count);
        size_t end = first + 1;
        const uint8_t category = shelf_catalog.category[shelf_catalog.order[first]];
        while(end < limit && shelf_catalog.category[shelf_catalog.order[end]] == category) {
            end++;
        }
        const AppGridShelfRow row = {first, end};
        if(page.selection >= first && page.selection < end) {
            page.previous = previous;
            page.current = row;
            page.index = page.total;
        } else if(page.current.end && !page.next.end) {
            page.next = row;
        }
        page.total++;
        page.last = first;
        previous = row;
        first = end;
    }
    return page;
}

static size_t app_grid_shelf_position(const AppGridShelfPage* page, size_t index) {
    return page->grouped ? shelf_catalog.order[index] : index;
}

static void app_grid_shelf_label(size_t position, char label[32]) {
    const ShelfCategory category =
        shelf_catalog.names[shelf_catalog.category[shelf_catalog.order[position]]];
    size_t length = MIN(category.length, 31u);
    // Don't split a UTF-8 character at the edge of a long folder name.
    while(length < category.length && length &&
          ((unsigned char)category.name[length] & 0xC0) == 0x80) {
        length--;
    }
    memcpy(label, category.name, length);
    label[length] = '\0';
}

static void app_grid_shelf_cell(
    Canvas* canvas,
    CompressIcon* decoder,
    const MenuItem* item,
    int32_t x,
    int32_t y,
    int32_t size,
    bool selected) {
    if(selected) {
        canvas_draw_rbox(canvas, x, y, size, size, 3);
        canvas_set_color(canvas, ColorWhite);
    }

    const int32_t scale = size > SHELF_SMALL_PITCH ? 2 : 1;
    const int32_t inset = (size - (int32_t)APP_GRID_ICON_SIDE * scale) / 2;
    app_grid_icon_draw(canvas, decoder, item->icon, x + inset, y + inset, scale);

    if(selected) canvas_set_color(canvas, ColorBlack);
}

static void app_grid_shelf_draw_row(
    Canvas* canvas,
    CompressIcon* decoder,
    const MenuModel* model,
    const AppGridShelfPage* page,
    AppGridShelfRow row,
    size_t shelf_index,
    int32_t y,
    bool active) {
    const int32_t pitch = active ? SHELF_LARGE_PITCH : SHELF_SMALL_PITCH;
    const int32_t size = active ? SHELF_LARGE_PITCH - 1 : SHELF_SMALL_PITCH;
    for(size_t cell = row.first; cell < row.end; cell++) {
        const size_t index = app_grid_shelf_position(page, cell);
        app_grid_shelf_cell(
            canvas,
            decoder,
            &model->items[index],
            (int32_t)(cell - row.first) * pitch,
            y,
            size,
            index == model->position);
    }

    if(!active) {
        char label[32];
        canvas_set_font(canvas, FontSecondary);
        if(page->grouped) {
            app_grid_shelf_label(row.first, label);
            menu_style_text_line(canvas, 62, y + 9, 60, label, 0, true, false);
        } else {
            snprintf(label, sizeof(label), "Shelf %zu", shelf_index + 1);
            canvas_draw_str_aligned(canvas, 120, y + 9, AlignRight, AlignBottom, label);
        }
    }
}

static void app_grid_shelf_draw(Canvas* canvas, MenuModel* model) {
    if(!model->count) return;
    const AppGridShelfPage page = app_grid_shelf_page(model);
    const size_t current = page.index;
    const size_t shelves = page.total;

    char counter[42];
    snprintf(counter, sizeof(counter), "%zu/%zu", current + 1, shelves);
    canvas_set_font(canvas, FontSecondary);
    const size_t tag_width = MIN((size_t)canvas_string_width(canvas, counter) + 7, 62u);
    const int32_t tag_x = 128 - (int32_t)tag_width;
    canvas_draw_rbox(canvas, tag_x, 1, tag_width, 11, 2);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_str_aligned(canvas, 125, 10, AlignRight, AlignBottom, counter);
    canvas_set_color(canvas, ColorBlack);

    int32_t title_x = 1;
    if(page.grouped) {
        char label[32];
        app_grid_shelf_label(page.current.first, label);
        const size_t width = MIN(canvas_string_width(canvas, label), 41u);
        menu_style_text_line(canvas, 1, 10, width + 1, label, 0, true, false);
        title_x = (int32_t)width + 4;
    }
    canvas_set_font(canvas, FontPrimary);
    menu_style_text_line(
        canvas,
        title_x,
        10,
        tag_x - title_x - 1,
        menu_style_label(&model->items[model->position], false),
        menu_style_scroll(model, true),
        true,
        false);

    const size_t first = page.previous.end ? page.previous.first : page.current.first;
    const size_t end = page.next.end ? page.next.end : page.current.end;
    size_t bytes = APP_GRID_ICON_BYTES;
    for(size_t i = first; i < end; i++) {
        const IconAnimation* icon = model->items[app_grid_shelf_position(&page, i)].icon;
        const size_t n = app_grid_icon_frame_bytes(
            icon_animation_get_width(icon), icon_animation_get_height(icon));
        if(n > bytes && n <= APP_GRID_ICON_DECODE_BYTES) bytes = n;
    }
    CompressIcon* decoder = compress_icon_alloc(bytes);
    if(page.previous.end) {
        app_grid_shelf_draw_row(
            canvas, decoder, model, &page, page.previous, current - 1, 13, false);
    }
    app_grid_shelf_draw_row(canvas, decoder, model, &page, page.current, current, 26, true);
    if(page.next.end) {
        app_grid_shelf_draw_row(canvas, decoder, model, &page, page.next, current + 1, 52, false);
    }
    compress_icon_free(decoder);

    if(shelves > 1) {
        const size_t track = 49;
        const size_t thumb = MAX(5u, track / shelves);
        const size_t offset = (track - thumb) * current / (shelves - 1);
        for(size_t y = 0; y < track; y += 2) {
            canvas_draw_dot(canvas, 125, 13 + y);
        }
        canvas_draw_box(canvas, 124, 13 + offset, 3, thumb);
    }
}

static size_t app_grid_shelf_navigate(MenuModel* model, InputKey key) {
    if(!model->count) return 0;
    const AppGridShelfPage page = app_grid_shelf_page(model);
    size_t next = page.selection;
    if(key == InputKeyLeft) {
        next = next ? next - 1 : model->count - 1;
    } else if(key == InputKeyRight) {
        next = (next + 1) % model->count;
    } else if(page.total > 1 && key == InputKeyUp) {
        next = page.previous.end ? page.previous.first : page.last;
    } else if(page.total > 1 && key == InputKeyDown) {
        next = page.next.end ? page.next.first : 0;
    }
    return app_grid_shelf_position(&page, next);
}

static const MenuStylePlugin menu_style_app_grid_shelf = {
    .draw = app_grid_shelf_draw,
    .navigate = app_grid_shelf_navigate,
};

static const FlipperAppPluginDescriptor app_grid_shelf_descriptor = {
    .appid = MENU_STYLE_PLUGIN_APP_ID,
    .ep_api_version = MENU_STYLE_PLUGIN_API_VERSION,
    .entry_point = &menu_style_app_grid_shelf,
};

const FlipperAppPluginDescriptor* menu_style_app_grid_shelf_ep(void) {
    shelf_catalog_init();
    return &app_grid_shelf_descriptor;
}
