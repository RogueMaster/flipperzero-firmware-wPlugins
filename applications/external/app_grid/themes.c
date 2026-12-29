/* Each theme places items from a read-only model on the 128 x 64 canvas.
 * Navigation lives in grid.c. Shared drawing and frame setup live in render.c. */
#include "render.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void draw_grid(const Grid* g, Canvas* c, int scale, int pitch, int line) {
    draw_top_bar(g, c);
    uint8_t cols = grid_layouts[g->layout].cols, fit = grid_layouts[g->layout].rows;
    uint16_t rows = row_count(g);
    uint8_t above = 0;
    for(uint8_t r = 0; r < fit && g->top + r < rows; r++) {
        Row row = row_at(g, (uint16_t)(g->top + r));
        int y = TOP_BAR + r * line;
        for(uint8_t col = 0; col < row.n; col++)
            draw_cell(g, c, (uint16_t)(row.first + col), col * pitch, y, scale);
        /* a rule where one section ends and the next begins */
        if(grid_layouts[g->layout].joined) {
            for(uint8_t s = 1; s < section_count(g); s++) {
                int col = g->first[s] - row.first;
                if(col > 0 && col < row.n) dots_down(c, col * pitch - 1, y + 1, y + line - 1);
            }
        } else if(r && row.section != above) {
            dots_across(c, 0, cols * pitch, y - 1);
        }
        above = row.section;
    }
    draw_scroll(c, TOP_BAR, fit * line - 1, g->top, fit, rows);
}

static void draw_icons(const Grid* g, Canvas* c) {
    draw_grid(g, c, 2, 24, 25);
}

static void draw_compact(const Grid* g, Canvas* c) {
    draw_grid(g, c, 1, 13, 12);
}

static void draw_list(const Grid* g, Canvas* c) {
    const int line = 13;
    char text[16];
    canvas_set_font(c, FontSecondary);
    canvas_draw_box(c, 0, 0, 128, 11);
    canvas_set_color(c, ColorWhite);
    canvas_draw_str(c, 3, 9, section_name(g, section_of(g, g->at)));
    position(g, text, sizeof(text));
    canvas_draw_str_aligned(c, 125, 9, AlignRight, AlignBottom, text);
    canvas_set_color(c, ColorBlack);

    uint8_t fit = grid_layouts[g->layout].rows;
    uint16_t rows = row_count(g);
    uint8_t above = 0;
    for(uint8_t r = 0; r < fit && g->top + r < rows; r++) {
        Row row = row_at(g, (uint16_t)(g->top + r));
        const GridItem* it = &g->items[g->cells[row.first]];
        int y = 12 + r * line;
        if(r && row.section != above) dots_across(c, 0, 122, y - 1);
        above = row.section;
        bool on = row.first == g->at, white = on && mark_under(g, c, 0, y, 122, 12, 2);
        bool marked = it->pinned && row.section != SectionPinned;
        draw_icon(c, it->icon, 3, y + 1, 1, white);
        draw_name(g, c, it->name, on, 17, y + 9, (marked ? 114 : 120) - 17, AlignLeft);
        if(marked) canvas_draw_box(c, 116, y + 4, 3, 3);
        if(on) mark_over(g, c, 0, y, 122, 12, 2);
        canvas_set_color(c, ColorBlack);
    }
    draw_scroll(c, 12, fit * line - 1, g->top, fit, rows);
}

static void draw_cover(const Grid* g, Canvas* c) {
    /* from the middle outwards: left edge of each icon, for the ones to the right */
    static const struct {
        uint8_t x, scale;
    } beside[] = {{89, 2}, {114, 1}};
    const int middle = 32;
    uint8_t s = section_of(g, g->at);
    char text[16];

    canvas_set_font(c, FontSecondary);
    for(int i = 0; i < 3; i++) { /* up and down change the folder */
        canvas_draw_box(c, 3 - i, 1 + i, (size_t)(1 + 2 * i), 1);
        canvas_draw_box(c, 3 - i, 7 - i, (size_t)(1 + 2 * i), 1);
    }
    canvas_draw_str(c, 9, 8, section_name(g, s));
    position(g, text, sizeof(text));
    canvas_draw_str_aligned(c, 127, 8, AlignRight, AlignBottom, text);

    const GridItem* it = &g->items[g->cells[g->at]];
    draw_icon(c, it->icon, 44, middle - 20, 4, false);
    for(int i = 0; i < 2; i++) {
        int scale = beside[i].scale, y = middle - 5 * scale;
        if(g->at + i + 1 < g->first[s + 1]) {
            draw_icon(c, g->items[g->cells[g->at + i + 1]].icon, beside[i].x, y, scale, false);
        }
        if(g->at - i - 1 >= g->first[s]) {
            draw_icon(
                c,
                g->items[g->cells[g->at - i - 1]].icon,
                128 - beside[i].x - 10 * scale,
                y,
                scale,
                false);
        }
    }
    if(it->pinned && s != SectionPinned) canvas_draw_box(c, 86, middle - 20, 3, 3);
    canvas_set_font(c, FontPrimary);
    draw_name(g, c, it->name, true, 1, 63, 126, AlignCenter);
}

/* one section as a row of cells up to `width`, scrolled sideways to keep the highlight in view */
static void draw_shelf_row(
    const Grid* g,
    Canvas* c,
    uint8_t section,
    int y,
    int scale,
    int pitch,
    int width) {
    uint16_t from = g->first[section], to = g->first[section + 1];
    int fit = width / pitch;
    if(g->at >= from && g->at < to && to - from > fit) {
        int start = g->at - fit / 2;
        if(start > to - fit) start = to - fit;
        if(start > from) from = (uint16_t)start;
    }
    for(int i = 0; i < fit && from + i < to; i++)
        draw_cell(g, c, (uint16_t)(from + i), i * pitch, y, scale);
}

/* a shelf above or below the current one, with its name */
static void draw_small_shelf(const Grid* g, Canvas* c, uint8_t section, int y) {
    const char* name = section_name(g, section);
    canvas_set_font(c, FontSecondary);
    int x = 120 - canvas_string_width(c, name);
    draw_shelf_row(g, c, section, y, 1, 12, x - 3);
    canvas_draw_str(c, x, y + 9, name);
}

static void draw_shelf(const Grid* g, Canvas* c) {
    draw_top_bar(g, c);
    uint8_t s = section_of(g, g->at), shown = 0, before = 0;
    for(uint8_t i = 0; i < section_count(g); i++) {
        if(!section_size(g, i)) continue;
        if(i < s) before++;
        shown++;
    }
    if(before) draw_small_shelf(g, c, section_beside(g, s, -1), 13);
    draw_shelf_row(g, c, s, 26, 2, 24, 120);
    if(before + 1 < shown) draw_small_shelf(g, c, section_beside(g, s, 1), 52);
    draw_scroll(c, TOP_BAR, 49, before, 1, shown);
}

/* A card turned away from the viewer: a white card with a black edge, its near side
 * `tall`, its far side `short`, the icon stretched over it. */
static void draw_turned(
    Canvas* c,
    const uint8_t* icon,
    int x,
    int w,
    int tall,
    int low,
    int middle,
    bool near_left) {
    for(int k = 0; k < w; k++) {
        int from_near = near_left ? k : w - 1 - k;
        int h = tall + (low - tall) * from_near / (w - 1), top = middle - h / 2;
        canvas_set_color(c, ColorWhite);
        canvas_draw_box(c, x + k, top, 1, (size_t)h);
        canvas_set_color(c, ColorBlack);
        if(k == 0 || k == w - 1) {
            canvas_draw_box(c, x + k, top, 1, (size_t)(h + 1));
            continue;
        }
        canvas_draw_dot(c, x + k, top);
        canvas_draw_dot(c, x + k, top + h);
        if(k < 2 || k > w - 3) continue;
        int col = (k - 2) * 10 / (w - 4), span = h - 4;
        for(int r = 0; r < span; r++) {
            if(lit(icon, r * 10 / span, col)) canvas_draw_dot(c, x + k, top + 2 + r);
        }
    }
}

/* Flow: the app faces you, three each side turn away, and the front one is reflected */
static void draw_flow(const Grid* g, Canvas* c) {
    static const struct {
        uint8_t w, tall, low;
    } sides[] = {{16, 28, 22}, {12, 22, 17}, {9, 17, 13}};
    const int middle = 24, card = 48, top = 9;
    uint8_t s = section_of(g, g->at);
    draw_heading(g, c);
    for(int side = -1; side <= 1; side += 2) {
        int at[3], x = side > 0 ? 82 : 45;
        for(int k = 0; k < 3; k++) {
            if(side > 0) {
                at[k] = x;
                x += sides[k].w - 3;
            } else {
                x -= sides[k].w - 3;
                at[k] = x;
            }
        }
        for(int k = 2; k >= 0; k--) { /* the farthest first, so the nearer ones cover them */
            int cell = g->at + side * (k + 1);
            if(cell < g->first[s] || cell >= g->first[s + 1]) continue;
            draw_turned(
                c,
                g->items[g->cells[cell]].icon,
                at[k],
                sides[k].w,
                sides[k].tall,
                sides[k].low,
                middle,
                side > 0);
        }
    }
    const GridItem* it = &g->items[g->cells[g->at]];
    canvas_draw_rbox(c, card, top, 32, 32, 2);
    canvas_set_color(c, ColorWhite);
    draw_icon(c, it->icon, card + 1, top + 1, 3, true);
    if(it->pinned && s != SectionPinned) canvas_draw_box(c, card + 27, top + 2, 3, 3);
    canvas_set_color(c, ColorBlack);
    /* the reflection: the card's lower edge upside down, a sparser pattern each row */
    for(int r = 0; r < 9; r++) {
        int every = 2 + r / 3, yy = 31 - r; /* the card's row being reflected */
        for(int xx = 0; xx < 32; xx++) {
            bool inside = !(yy >= 30 && (xx < 2 || xx > 29));
            bool white = lit(it->icon, (yy - 1) / 3, (xx - 1) / 3) && xx >= 1 && yy >= 1 &&
                         xx <= 30 && yy <= 30;
            if(inside && !white && (card + xx + r) % every == 0)
                canvas_draw_dot(c, card + xx, top + 33 + r);
        }
    }
    canvas_set_font(c, FontPrimary);
    draw_name(g, c, it->name, true, 1, 63, 126, AlignCenter);
}

/* Dock: one row along the bottom, magnified around the highlight */
static void draw_dock(const Grid* g, Canvas* c) {
    const int base = 60, gap = 3;
    uint8_t s = section_of(g, g->at);
    int from = g->first[s], to = g->first[s + 1];
    draw_heading(g, c);
    canvas_set_font(c, FontPrimary);
    draw_name(g, c, g->items[g->cells[g->at]].name, true, 1, 21, 126, AlignCenter);
    for(int x = 0; x < 128; x += 2)
        canvas_draw_dot(c, x, base + 1);
    int middle = 64 - 15;
    draw_icon(c, g->items[g->cells[g->at]].icon, middle, base - 30, 3, false);
    canvas_draw_box(c, 63, base + 2, 3, 2);
    for(int side = -1; side <= 1; side += 2) {
        int x = side > 0 ? middle + 30 + gap : middle - gap;
        for(int cell = g->at + side; cell >= from && cell < to; cell += side) {
            int scale = cell == g->at + side ? 2 : 1, size = 10 * scale;
            if(side < 0) x -= size;
            if(x >= 128 || x + size <= 0) break;
            draw_icon(c, g->items[g->cells[cell]].icon, x, base - size, scale, false);
            x += side > 0 ? size + gap : -gap;
        }
    }
}

/* sine of whole degrees, times 1024 (Bhaskara's approximation, close enough to draw with) */
static int sine(int deg) {
    deg = (deg % 360 + 360) % 360;
    int sign = deg >= 180 ? -1 : 1;
    if(deg >= 180) deg -= 180;
    int p = deg * (180 - deg);
    return sign * 4096 * p / (40500 - p);
}

/* Ring: up to eight of the folder's apps round a ring, the front one large, the far ones faint */
static void draw_ring(const Grid* g, Canvas* c) {
    uint8_t s = section_of(g, g->at);
    int from = g->first[s], n = section_size(g, s), shown = n < 8 ? n : 8;
    struct {
        int x, y, depth, cell;
    } spot[8];
    int count = 0;
    draw_heading(g, c);
    for(int k = -(shown - 1) / 2; k <= shown / 2; k++) {
        int angle = 90 + k * 360 / shown, i = count++;
        spot[i].x = 64 + 46 * sine(angle + 90) / 1024;
        spot[i].y = 25 + 11 * sine(angle) / 1024;
        spot[i].depth = sine(angle);
        spot[i].cell = from + ((g->at - from + k) % n + n) % n;
        for(int j = i; j > 0 && spot[j - 1].depth > spot[j].depth; j--) { /* back to front */
            int x = spot[j].x, y = spot[j].y, d = spot[j].depth, cl = spot[j].cell;
            spot[j] = spot[j - 1];
            spot[j - 1].x = x, spot[j - 1].y = y, spot[j - 1].depth = d, spot[j - 1].cell = cl;
        }
    }
    for(int i = 0; i < count; i++) {
        const uint8_t* icon = g->items[g->cells[spot[i].cell]].icon;
        if(spot[i].cell == g->at) {
            int x = spot[i].x - 12, y = spot[i].y - 12;
            bool white = mark_under(g, c, x, y, 24, 24, 3);
            if(g->mark == GridMarkDots)
                draw_haloed(c, icon, x + 2, y + 2, 2);
            else
                draw_icon(c, icon, x + 2, y + 2 - lift(g, true, 2), 2, white);
            mark_over(g, c, x, y, 24, 24, 3);
        } else if(spot[i].depth < -300) {
            for(int row = 0; row < 10; row++) {
                for(int col = (row % 2); col < 10; col += 2) {
                    if(lit(icon, row, col))
                        canvas_draw_dot(c, spot[i].x - 5 + col, spot[i].y - 5 + row);
                }
            }
        } else {
            draw_icon(c, icon, spot[i].x - 5, spot[i].y - 5, 1, false);
        }
    }
    canvas_set_font(c, FontPrimary);
    draw_name(g, c, g->items[g->cells[g->at]].name, true, 1, 63, 126, AlignCenter);
}

/* the black band with the folder's name and the position, as in List */
static void draw_band(const Grid* g, Canvas* c) {
    char text[16];
    canvas_set_font(c, FontSecondary);
    canvas_draw_box(c, 0, 0, 128, 11);
    canvas_set_color(c, ColorWhite);
    canvas_draw_str(c, 3, 9, section_name(g, section_of(g, g->at)));
    position(g, text, sizeof(text));
    canvas_draw_str_aligned(c, 125, 9, AlignRight, AlignBottom, text);
    canvas_set_color(c, ColorBlack);
}

/* Tiles: three across, two down, each icon over its name */
static void draw_tiles(const Grid* g, Canvas* c) {
    draw_band(g, c);
    uint16_t rows = row_count(g);
    uint8_t above = 0;
    char name[GRID_NAME];
    for(uint8_t r = 0; r < 2 && g->top + r < rows; r++) {
        Row row = row_at(g, (uint16_t)(g->top + r));
        int y = 13 + r * 26;
        if(r && row.section != above) dots_across(c, 0, 126, y - 1);
        above = row.section;
        for(uint8_t col = 0; col < row.n; col++) {
            uint16_t cell = (uint16_t)(row.first + col);
            const GridItem* it = &g->items[g->cells[cell]];
            int x = col * 42 + 1;
            bool on = cell == g->at, white = on && mark_under(g, c, x, y, 41, 25, 3);
            int room = g->mark == GridMarkOutline ? 35 : 38, left = x + 20 - room / 2;
            bool moving = name_part(g, c, it->name, on, room, name);
            int w = canvas_string_width(c, name), from = moving ? left : x + 20 - w / 2;
            if(on && g->mark == GridMarkDots) {
                canvas_set_color(c, ColorWhite);
                canvas_draw_box(c, from - 1, y + 14, w + 3, 10);
                canvas_set_color(c, ColorBlack);
                draw_haloed(c, it->icon, x + 15, y + 2, 1);
            } else {
                draw_icon(c, it->icon, x + 15, y + 2 - lift(g, on, 1), 1, white);
            }
            canvas_draw_str(c, from, y + 22, name);
            if(it->pinned && cell >= g->first[SectionPinned + 1])
                canvas_draw_box(c, x + 35, y + 2, 3, 3);
            if(on) mark_over(g, c, x, y, 41, 25, 3);
            canvas_set_color(c, ColorBlack);
        }
    }
}

/* Pages: a page of four by two for the folder, its name above and a dot for each folder */
static void draw_pages(const Grid* g, Canvas* c) {
    uint8_t s = section_of(g, g->at);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str_aligned(c, 64, 9, AlignCenter, AlignBottom, section_name(g, s));
    uint16_t first = row_of(g, g->first[s]), rows = rows_for(g, section_size(g, s));
    uint16_t at = (uint16_t)(row_of(g, g->at) - first), top = at > 1 ? (uint16_t)(at - 1) : 0;
    for(uint8_t r = 0; r < 2 && top + r < rows; r++) {
        Row row = row_at(g, (uint16_t)(first + top + r));
        for(uint8_t col = 0; col < row.n; col++)
            draw_cell(g, c, (uint16_t)(row.first + col), 8 + col * 28, 11 + r * 24, 2);
    }
    uint8_t total = 0, here = 0;
    for(uint8_t i = 0; i < section_count(g); i++) {
        if(!section_size(g, i)) continue;
        if(i == s) here = total;
        total++;
    }
    if(total * 5 <= 124) {
        int x = 64 - total * 5 / 2;
        for(uint8_t k = 0; k < total; k++) {
            if(k == here)
                canvas_draw_box(c, x + k * 5, 60, 3, 3);
            else
                canvas_draw_dot(c, x + k * 5 + 1, 61);
        }
    } else {
        char text[16];
        snprintf(text, sizeof(text), "%u/%u", here + 1u, (unsigned)total);
        canvas_set_font(c, FontSecondary);
        canvas_draw_str_aligned(c, 64, 63, AlignCenter, AlignBottom, text);
    }
    if(rows > 2) draw_scroll(c, 11, 48, top, 2, rows);
}

/* how many folders have apps, and where `section` is among them */
static uint8_t folders_with_apps(const Grid* g, uint8_t section, uint8_t* here) {
    uint8_t total = 0;
    for(uint8_t i = 0; i < section_count(g); i++) {
        if(!section_size(g, i)) continue;
        if(i == section) *here = total;
        total++;
    }
    return total;
}

/* Columns: the folders down the left, the folder's apps down the right */
static void draw_columns(const Grid* g, Canvas* c) {
    const int split = 48, line = 12, fit = 5, folders = 6;
    uint8_t s = section_of(g, g->at), here = 0;
    uint8_t total = folders_with_apps(g, s, &here);
    int start = here - folders / 2;
    if(start > total - folders) start = total - folders;
    if(start < 0) start = 0;
    char name[GRID_NAME];
    canvas_set_font(c, FontSecondary);
    for(uint8_t i = 0, k = 0; i < section_count(g); i++) {
        if(!section_size(g, i)) continue;
        int row = k++ - start, y = 1 + row * 10;
        if(row < 0 || row >= folders) continue;
        fit_name(c, section_name(g, i), name, sizeof(name), split - 10);
        if(i == s) {
            canvas_draw_rbox(c, 0, y, (size_t)(split - 2), 10, 2);
            canvas_set_color(c, ColorWhite);
            for(int t = 0; t < 3; t++)
                canvas_draw_box(c, split - 7 + t, y + 2 + t, 1, (size_t)(6 - 2 * t));
        }
        canvas_draw_str(c, 3, y + 8, name);
        canvas_set_color(c, ColorBlack);
    }
    dots_down(c, split, 0, 64);

    uint16_t from = g->first[s];
    int n = section_size(g, s), at = g->at - from, top = at - fit / 2;
    if(top > n - fit) top = n - fit;
    if(top < 0) top = 0;
    for(int r = 0; r < fit && top + r < n; r++) {
        uint16_t cell = (uint16_t)(from + top + r);
        const GridItem* it = &g->items[g->cells[cell]];
        int y = 2 + r * line, x = split + 2;
        bool on = cell == g->at, white = on && mark_under(g, c, x, y, 121 - x, 12, 2);
        bool marked = it->pinned && s != SectionPinned;
        draw_icon(c, it->icon, x + 2, y + 1, 1, white);
        draw_name(g, c, it->name, on, x + 15, y + 9, (marked ? 114 : 119) - (x + 15), AlignLeft);
        if(marked) canvas_draw_box(c, 116, y + 4, 3, 3);
        if(on) mark_over(g, c, x, y, 121 - x, 12, 2);
        canvas_set_color(c, ColorBlack);
    }
    if(n > fit) draw_scroll(c, 2, fit * line - 1, top, fit, n);
}

/* Wheel: the apps roll up and down a drum past the highlight in the middle. The nearest
 * rows have their icons; the far ones are names alone. */
static void draw_wheel(const Grid* g, Canvas* c) {
    static const struct {
        int8_t k, y;
    } rows[] = {{-2, 0}, {-1, 10}, {1, 44}, {2, 55}};
    const int band = 21, tall = 22, text = 28;
    int n = g->cell_count;
    char name[GRID_NAME];
    canvas_set_font(c, FontSecondary);
    for(size_t i = 0; i < sizeof(rows) / sizeof(rows[0]); i++) {
        int k = rows[i].k, y = rows[i].y, kk = k < 0 ? -k : k;
        if(n <= 2 * kk) continue; /* too few apps to go round this far without repeats */
        uint16_t cell = (uint16_t)((g->at + k + n * 2) % n),
                 nearer = (uint16_t)((cell - (k > 0 ? 1 : -1) + n) % n);
        const GridItem* it = &g->items[g->cells[cell]];
        fit_name(c, it->name, name, sizeof(name), 126 - text);
        if(kk == 1) {
            draw_icon(c, it->icon, 9, y, 1, false);
            canvas_draw_str(c, text, y + 9, name);
        } else {
            canvas_draw_str(c, text, y + 7, name);
        }
        if(section_of(g, cell) != section_of(g, nearer)) {
            int line = k < -1 ? 9 : k < 0 ? 20 : k < 2 ? 43 : 54;
            dots_across(c, 0, 128, line);
        }
    }
    uint8_t s = section_of(g, g->at);
    const GridItem* it = &g->items[g->cells[g->at]];
    bool white = mark_under(g, c, 0, band, 128, tall, 3), dots = g->mark == GridMarkDots;
    if(dots) {
        canvas_set_color(c, ColorWhite);
        canvas_draw_box(c, text - 2, band + 2, 128 - text - 1, tall - 4);
        canvas_set_color(c, ColorBlack);
        draw_haloed(c, it->icon, 4, band + 1, 2);
    } else {
        draw_icon(c, it->icon, 4, band + 1 - lift(g, true, 2), 2, white);
    }
    bool marked = it->pinned && s != SectionPinned;
    canvas_set_font(c, FontPrimary);
    draw_name(g, c, it->name, true, text, band + 11, (marked ? 119 : 125) - text, AlignLeft);
    if(marked) canvas_draw_box(c, 122, band + 3, 3, 3);
    position(g, name, sizeof(name));
    canvas_set_font(c, FontSecondary);
    int w = canvas_string_width(c, name);
    canvas_draw_str_aligned(c, 125, band + 20, AlignRight, AlignBottom, name);
    char folder[GRID_NAME];
    fit_name(c, section_name(g, s), folder, sizeof(folder), 125 - w - 4 - text);
    canvas_draw_str(c, text, band + 20, folder);
    mark_over(g, c, 0, band, 128, tall, 3);
    canvas_set_color(c, ColorBlack);
}

/* Stack: the app's card in front, the next three in its folder peeking out above it, going
 * round to the folder's first apps at its end. Lift only draws its bar: raised, the card
 * would cover the name on the card behind. */
static void draw_stack(const Grid* g, Canvas* c) {
    const int peek = 9, front = 27, inset = 4;
    uint8_t s = section_of(g, g->at);
    int from = g->first[s], n = section_size(g, s);
    char text[GRID_NAME];
    canvas_set_font(c, FontSecondary);
    for(int k = 3; k >= 1; k--) { /* the farthest first, so the nearer ones cover them */
        int cell = from + (g->at - from + k) % n, y = front - k * peek, x = k * inset,
            w = 128 - 2 * x;
        if(k >= n) continue;
        canvas_set_color(c, ColorWhite);
        canvas_draw_rbox(c, x, y, (size_t)w, (size_t)(64 - y), 3);
        canvas_set_color(c, ColorBlack);
        canvas_draw_rframe(c, x, y, (size_t)w, (size_t)(64 - y + 4), 3);
        fit_name(c, g->items[g->cells[cell]].name, text, sizeof(text), w - 10);
        canvas_draw_str(c, x + 5, y + 8, text);
    }
    const GridItem* it = &g->items[g->cells[g->at]];
    int y = front, h = 64 - front;
    canvas_set_color(c, ColorWhite);
    canvas_draw_rbox(c, 0, y, 128, (size_t)h, 4);
    canvas_set_color(c, ColorBlack);
    bool white = mark_under(g, c, 0, y, 128, h, 4), dots = g->mark == GridMarkDots;
    if(!white) {
        canvas_draw_rframe(c, 0, y, 128, (size_t)h, 4);
        canvas_set_color(c, ColorBlack);
    }
    if(dots) {
        canvas_set_color(c, ColorWhite);
        canvas_draw_box(c, 30, y + 4, 95, h - 8);
        canvas_set_color(c, ColorBlack);
        draw_haloed(c, it->icon, 6, y + 8, 2);
    } else {
        draw_icon(c, it->icon, 6, y + 8, 2, white);
    }
    bool marked = it->pinned && s != SectionPinned;
    canvas_set_font(c, FontPrimary);
    draw_name(g, c, it->name, true, 32, y + 17, (marked ? 117 : 124) - 32, AlignLeft);
    if(marked) canvas_draw_box(c, 120, y + 5, 3, 3);
    canvas_set_font(c, FontSecondary);
    position(g, text, sizeof(text));
    int w = canvas_string_width(c, text);
    canvas_draw_str_aligned(c, 123, y + 29, AlignRight, AlignBottom, text);
    char folder[GRID_NAME];
    fit_name(c, section_name(g, s), folder, sizeof(folder), 123 - w - 4 - 32);
    canvas_draw_str(c, 32, y + 29, folder);
    mark_over(g, c, 0, y, 128, h, 4);
    canvas_set_color(c, ColorBlack);
}

/* One registration supplies the saved ID, settings label, movement and drawing. */
const GridLayoutSpec grid_layouts[GridLayoutCount] = {
#define GRID_LAYOUT(label, slug, nav, width, height, join) \
    [GridLayout##label] = {#label, draw_##slug, Nav##nav, width, height, join},
#include "layouts.def"
#undef GRID_LAYOUT
};
