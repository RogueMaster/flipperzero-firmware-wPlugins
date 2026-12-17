#include "grid.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    SectionPinned,
    SectionRecent,
    SectionFolders
};

#define TOP_BAR 14

/* Layouts with rows flow the apps into rows of `cols` and scroll to keep the
 * highlight among the `rows` on screen. Each section starts a new row, unless they
 * are `joined`. The layouts without rows have one strip per section. */
static const struct {
    const char* name;
    uint8_t cols, rows;
    bool joined;
} layouts[GridLayoutCount] = {
    [GridLayoutIcons] = {"Icons", 5, 2, false},
    [GridLayoutSmall] = {"Compact", 9, 4, true},
    [GridLayoutList] = {"List", 1, 4, false},
    [GridLayoutCover] = {"Cover", 0, 0, false},
    [GridLayoutShelf] = {"Shelf", 0, 0, false},
};

/* ---- sections and rows --------------------------------------------------- */

static uint8_t section_count(const Grid* g) {
    return (uint8_t)(SectionFolders + g->group_count);
}

static const char* section_name(const Grid* g, uint8_t section) {
    if(section == SectionPinned) return "Pinned";
    if(section == SectionRecent) return "Recent";
    return g->groups[section - SectionFolders];
}

static uint16_t section_size(const Grid* g, uint8_t section) {
    return (uint16_t)(g->first[section + 1] - g->first[section]);
}

static uint8_t section_of(const Grid* g, uint16_t cell) {
    uint8_t s = 0;
    while(g->first[s + 1] <= cell)
        s++;
    return s;
}

/* the next section that has apps in it, going round at the ends */
static uint8_t section_beside(const Grid* g, uint8_t section, int step) {
    uint8_t n = section_count(g);
    do {
        section = (uint8_t)((section + n + step) % n);
    } while(!section_size(g, section));
    return section;
}

static uint16_t rows_for(const Grid* g, uint16_t cells) {
    uint8_t cols = layouts[g->layout].cols;
    return (uint16_t)((cells + cols - 1) / cols);
}

static uint16_t row_count(const Grid* g) {
    if(layouts[g->layout].joined) return rows_for(g, g->cell_count);
    uint16_t rows = 0;
    for(uint8_t s = 0; s < section_count(g); s++)
        rows = (uint16_t)(rows + rows_for(g, section_size(g, s)));
    return rows;
}

static uint16_t row_of(const Grid* g, uint16_t cell) {
    uint8_t cols = layouts[g->layout].cols;
    if(layouts[g->layout].joined) return cell / cols;
    uint16_t rows = 0;
    uint8_t section = section_of(g, cell);
    for(uint8_t s = 0; s < section; s++)
        rows = (uint16_t)(rows + rows_for(g, section_size(g, s)));
    return (uint16_t)(rows + (cell - g->first[section]) / cols);
}

typedef struct {
    uint16_t first; /* cell */
    uint8_t n, section; /* the section of its first cell */
} Row;

/* `row` has to exist */
static Row row_at(const Grid* g, uint16_t row) {
    uint8_t s = 0, cols = layouts[g->layout].cols;
    uint16_t from = 0, to = g->cell_count;
    if(!layouts[g->layout].joined) {
        for(uint16_t rows; row >= (rows = rows_for(g, section_size(g, s))); s++)
            row = (uint16_t)(row - rows);
        from = g->first[s];
        to = g->first[s + 1];
    }
    from = (uint16_t)(from + row * cols);
    return (Row){from, to - from < cols ? (uint8_t)(to - from) : cols, section_of(g, from)};
}

/* moves the highlight, and scrolls as little as it takes to show it */
static void show(Grid* g, uint16_t cell) {
    g->at = cell;
    uint8_t fit = layouts[g->layout].rows;
    if(!fit) return;
    uint16_t row = row_of(g, cell), rows = row_count(g);
    if(row < g->top) g->top = row;
    if(row >= g->top + fit) g->top = (uint16_t)(row - fit + 1);
    /* the last screenful should not leave an empty row when there is more to show */
    if(rows <= fit)
        g->top = 0;
    else if(g->top > rows - fit)
        g->top = (uint16_t)(rows - fit);
}

/* the same, with the start of a section at the top of the screen */
static void show_section(Grid* g, uint8_t section) {
    if(layouts[g->layout].cols) g->top = row_of(g, g->first[section]);
    show(g, g->first[section]);
}

/* ---- the model ----------------------------------------------------------- */

GridItem* grid_selected(Grid* g) {
    return g->cell_count ? &g->items[g->cells[g->at]] : NULL;
}

void grid_make_room(Grid* g, uint16_t room) {
    free(g->items);
    free(g->cells);
    g->items = room ? calloc(room, sizeof(g->items[0])) : NULL;
    g->cells = room ? calloc(room + GRID_PINS + GRID_RECENTS, sizeof(g->cells[0])) : NULL;
    g->room = room;
    g->count = g->cell_count = 0;
    g->group_count = g->recent_count = 0;
}

void grid_layout(Grid* g) {
    /* stay on the same app in the same section if it is still there */
    bool had = g->cell_count > 0;
    uint16_t item = had ? g->cells[g->at] : 0, at = g->at;
    uint8_t section = had ? section_of(g, g->at) : 0;

    uint16_t cells = 0, pins = 0;
    for(uint8_t s = 0; s < section_count(g); s++) {
        g->first[s] = cells;
        if(s == SectionRecent) {
            for(uint8_t i = 0; i < g->recent_count; i++)
                g->cells[cells++] = g->recent[i];
            continue;
        }
        for(uint16_t i = 0; i < g->count; i++) {
            const GridItem* it = &g->items[i];
            if(s == SectionPinned ? it->pinned && pins++ < GRID_PINS :
                                    it->group == s - SectionFolders) {
                g->cells[cells++] = i;
            }
        }
    }
    g->first[section_count(g)] = g->cell_count = cells;

    if(!cells) {
        g->at = g->top = 0;
        return;
    }
    if(!had) at = g->top = 0;
    if(at >= cells) at = (uint16_t)(cells - 1);
    for(uint16_t c = g->first[section]; had && c < g->first[section + 1]; c++) {
        if(g->cells[c] == item) at = c;
    }
    show(g, at);
}

void grid_remember(const Grid* g, GridPlace* place) {
    memset(place, 0, sizeof(*place));
    if(!g->cell_count) return;
    memcpy(place->file, g->items[g->cells[g->at]].file, sizeof(place->file));
    strncpy(place->section, section_name(g, section_of(g, g->at)), sizeof(place->section) - 1);
    if(layouts[g->layout].cols) place->below_top = (uint8_t)(row_of(g, g->at) - g->top);
}

void grid_return(Grid* g, const GridPlace* place) {
    for(uint8_t s = 0; place->file[0] && s < section_count(g); s++) {
        if(strcmp(section_name(g, s), place->section)) continue;
        for(uint16_t c = g->first[s]; c < g->first[s + 1]; c++) {
            if(strncmp(g->items[g->cells[c]].file, place->file, GRID_FILE)) continue;
            if(layouts[g->layout].cols) {
                uint16_t row = row_of(g, c);
                g->top = row > place->below_top ? (uint16_t)(row - place->below_top) : 0;
            }
            show(g, c);
            return;
        }
    }
}

void grid_touch(Grid* g, uint16_t item) {
    uint8_t at = 0;
    while(at < g->recent_count && g->recent[at] != item)
        at++;
    if(at == g->recent_count && g->recent_count < GRID_RECENTS) g->recent_count++;
    if(at >= GRID_RECENTS) at = GRID_RECENTS - 1;
    memmove(g->recent + 1, g->recent, at * sizeof(g->recent[0]));
    g->recent[0] = item;
}

/* ---- keys ---------------------------------------------------------------- */

/* one app along, going round at the ends */
static void step_cell(Grid* g, int step) {
    show(g, (uint16_t)((g->at + g->cell_count + step) % g->cell_count));
}

/* one row up or down, keeping the column where the row is long enough */
static void step_row(Grid* g, int step) {
    uint16_t rows = row_count(g), row = row_of(g, g->at);
    uint16_t col = (uint16_t)(g->at - row_at(g, row).first);
    Row to = row_at(g, (uint16_t)((row + rows + step) % rows));
    show(g, (uint16_t)(to.first + (col < to.n ? col : to.n - 1)));
}

/* to the start of this section, then to the ones before it */
static void back_section(Grid* g) {
    uint8_t s = section_of(g, g->at);
    show_section(g, g->at > g->first[s] ? s : section_beside(g, s, -1));
}

static void next_section(Grid* g, int step) {
    show_section(g, section_beside(g, section_of(g, g->at), step));
}

GridResult grid_key(Grid* g, GridKey key, GridPress press) {
    if(key == GridBack) {
        if(press == GridShort) return GridExit;
        if(press != GridLong || !g->cell_count) return GridNothing;
        g->layout = (uint8_t)((g->layout + 1) % GridLayoutCount);
        g->announce = true;
        show(g, g->at);
        return GridChanged;
    }
    if(!g->cell_count) return GridNothing;
    g->announce = false;

    if(key == GridOk) {
        if(press == GridShort) return GridLaunch;
        if(press != GridLong) return GridNothing;
        GridItem* it = grid_selected(g);
        uint8_t pins = 0;
        for(uint16_t i = 0; i < g->count; i++)
            pins = (uint8_t)(pins + g->items[i].pinned);
        if(!it->pinned && pins >= GRID_PINS) return GridNothing;
        it->pinned = !it->pinned;
        grid_layout(g);
        return GridChanged;
    }

    bool across = key == GridLeft || key == GridRight;
    int step = key == GridLeft || key == GridUp ? -1 : 1;
    switch(g->layout) {
    case GridLayoutList: /* up and down by app, across by folder */
        if(!across)
            step_row(g, step);
        else if(press == GridLong)
            break;
        else if(step < 0)
            back_section(g);
        else
            next_section(g, step);
        break;
    case GridLayoutCover: /* across by app, up and down by folder */
    case GridLayoutShelf:
        if(press == GridLong) break;
        if(across)
            step_cell(g, step);
        else
            next_section(g, step);
        break;
    default: /* grids: holding up or down strides over whole sections */
        if(across) {
            if(press != GridLong) step_cell(g, step);
        } else if(press == GridShort) {
            step_row(g, step);
        } else if(step < 0) {
            back_section(g);
        } else {
            next_section(g, step);
        }
        break;
    }
    return GridNothing;
}

/* ---- drawing ------------------------------------------------------------- */

/* a 10x10 icon, enlarged */
static void draw_icon(Canvas* c, const uint8_t* icon, int x, int y, int scale) {
    for(int row = 0; row < 10; row++) {
        for(int col = 0; col < 10; col++) {
            if(!(icon[row * 2 + col / 8] >> (col % 8) & 1)) continue;
            canvas_draw_box(c, x + col * scale, y + row * scale, (size_t)scale, (size_t)scale);
        }
    }
}

/* an app's icon in a square cell, with the highlight if it is the current one */
static void draw_cell(const Grid* g, Canvas* c, uint16_t cell, int x, int y, int scale) {
    const GridItem* it = &g->items[g->cells[cell]];
    int margin = scale > 1 ? 2 : 1, size = 10 * scale + 2 * margin;
    if(cell == g->at) {
        canvas_draw_rbox(c, x, y, (size_t)size, (size_t)size, scale > 1 ? 3 : 1);
        canvas_set_color(c, ColorWhite);
    }
    draw_icon(c, it->icon, x + margin, y + margin, scale);
    /* a corner mark on pinned apps where they also appear in their own folder */
    if(it->pinned && cell >= g->first[SectionPinned + 1]) {
        if(scale > 1)
            canvas_draw_box(c, x + size - 4, y + 1, 3, 3);
        else
            canvas_draw_box(c, x + size - 2, y, 2, 2);
    }
    canvas_set_color(c, ColorBlack);
}

static void dots_across(Canvas* c, int x, int to, int y) {
    for(; x < to; x += 3)
        canvas_draw_dot(c, x, y);
}

static void dots_down(Canvas* c, int x, int y, int to) {
    for(; y < to; y += 2)
        canvas_draw_dot(c, x, y);
}

/* white on black in the top right corner, clearing what is under it */
static void draw_tag(Canvas* c, const char* text) {
    canvas_set_font(c, FontSecondary);
    int w = canvas_string_width(c, text);
    canvas_set_color(c, ColorWhite);
    canvas_draw_box(c, 128 - w - 9, 0, (size_t)(w + 9), 12);
    canvas_set_color(c, ColorBlack);
    canvas_draw_rbox(c, 128 - w - 7, 1, (size_t)(w + 7), 11, 2);
    canvas_set_color(c, ColorWhite);
    canvas_draw_str(c, 128 - w - 3, 10, text);
    canvas_set_color(c, ColorBlack);
}

/* the highlighted app's name, and which section it is in */
static void draw_top_bar(const Grid* g, Canvas* c) {
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 1, 10, g->items[g->cells[g->at]].name);
    if(!g->announce) draw_tag(c, section_name(g, section_of(g, g->at)));
}

static void draw_scroll(Canvas* c, int y, int track, int at, int shown, int total) {
    int thumb = track, offset = 0;
    if(total > shown) {
        thumb = track * shown / total;
        if(thumb < 5) thumb = 5;
        offset = (track - thumb) * at / (total - shown);
    }
    for(int dot = y; dot < y + track; dot += 2)
        canvas_draw_dot(c, 125, dot);
    canvas_draw_box(c, 124, y + offset, 3, (size_t)thumb);
}

/* "3/12": where the highlight is in its section */
static void position(const Grid* g, char* text, size_t size) {
    uint8_t s = section_of(g, g->at);
    snprintf(
        text, size, "%u/%u", (unsigned)(g->at - g->first[s] + 1), (unsigned)section_size(g, s));
}

static void draw_grid(const Grid* g, Canvas* c, int scale, int pitch, int line) {
    draw_top_bar(g, c);
    uint8_t cols = layouts[g->layout].cols, fit = layouts[g->layout].rows;
    uint16_t rows = row_count(g);
    uint8_t above = 0;
    for(uint8_t r = 0; r < fit && g->top + r < rows; r++) {
        Row row = row_at(g, (uint16_t)(g->top + r));
        int y = TOP_BAR + r * line;
        for(uint8_t col = 0; col < row.n; col++)
            draw_cell(g, c, (uint16_t)(row.first + col), col * pitch, y, scale);
        /* a rule where one section ends and the next begins */
        if(layouts[g->layout].joined) {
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

static void draw_list(const Grid* g, Canvas* c) {
    const int line = 13;
    char text[16];
    canvas_set_font(c, FontSecondary);
    canvas_draw_box(c, 0, 0, 128, 11);
    canvas_set_color(c, ColorWhite);
    canvas_draw_str(c, 3, 9, section_name(g, section_of(g, g->at)));
    position(g, text, sizeof(text));
    if(!g->announce) canvas_draw_str_aligned(c, 125, 9, AlignRight, AlignBottom, text);
    canvas_set_color(c, ColorBlack);

    uint8_t fit = layouts[g->layout].rows;
    uint16_t rows = row_count(g);
    uint8_t above = 0;
    for(uint8_t r = 0; r < fit && g->top + r < rows; r++) {
        Row row = row_at(g, (uint16_t)(g->top + r));
        const GridItem* it = &g->items[g->cells[row.first]];
        int y = 12 + r * line;
        if(r && row.section != above) dots_across(c, 0, 122, y - 1);
        above = row.section;
        if(row.first == g->at) {
            canvas_draw_rbox(c, 0, y, 122, 12, 2);
            canvas_set_color(c, ColorWhite);
        }
        draw_icon(c, it->icon, 3, y + 1, 1);
        canvas_draw_str(c, 17, y + 9, it->name);
        if(it->pinned && row.section != SectionPinned) canvas_draw_box(c, 116, y + 4, 3, 3);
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
    if(!g->announce) canvas_draw_str_aligned(c, 127, 8, AlignRight, AlignBottom, text);

    const GridItem* it = &g->items[g->cells[g->at]];
    draw_icon(c, it->icon, 44, middle - 20, 4);
    for(int i = 0; i < 2; i++) {
        int scale = beside[i].scale, y = middle - 5 * scale;
        if(g->at + i + 1 < g->first[s + 1]) {
            draw_icon(c, g->items[g->cells[g->at + i + 1]].icon, beside[i].x, y, scale);
        }
        if(g->at - i - 1 >= g->first[s]) {
            draw_icon(
                c,
                g->items[g->cells[g->at - i - 1]].icon,
                128 - beside[i].x - 10 * scale,
                y,
                scale);
        }
    }
    if(it->pinned && s != SectionPinned) canvas_draw_box(c, 86, middle - 20, 3, 3);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str_aligned(c, 64, 63, AlignCenter, AlignBottom, it->name);
}

/* one section as a row of cells up to `width`, scrolled sideways to keep the highlight in view */
static void
    draw_shelf(const Grid* g, Canvas* c, uint8_t section, int y, int scale, int pitch, int width) {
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
    draw_shelf(g, c, section, y, 1, 12, x - 3);
    canvas_draw_str(c, x, y + 9, name);
}

static void draw_shelves(const Grid* g, Canvas* c) {
    draw_top_bar(g, c);
    uint8_t s = section_of(g, g->at), shown = 0, before = 0;
    for(uint8_t i = 0; i < section_count(g); i++) {
        if(!section_size(g, i)) continue;
        if(i < s) before++;
        shown++;
    }
    if(before) draw_small_shelf(g, c, section_beside(g, s, -1), 13);
    draw_shelf(g, c, s, 26, 2, 24, 120);
    if(before + 1 < shown) draw_small_shelf(g, c, section_beside(g, s, 1), 52);
    draw_scroll(c, TOP_BAR, 49, before, 1, shown);
}

void grid_draw(const Grid* g, Canvas* c) {
    canvas_clear(c);
    canvas_set_color(c, ColorBlack);
    if(!g->cell_count) {
        canvas_set_font(c, FontPrimary);
        canvas_draw_str_aligned(c, 64, 26, AlignCenter, AlignCenter, "No apps found");
        canvas_set_font(c, FontSecondary);
        canvas_draw_str_aligned(c, 64, 40, AlignCenter, AlignCenter, "Put .fap files in SD/apps");
        return;
    }
    switch(g->layout) {
    case GridLayoutSmall:
        draw_grid(g, c, 1, 13, 12);
        break;
    case GridLayoutList:
        draw_list(g, c);
        break;
    case GridLayoutCover:
        draw_cover(g, c);
        break;
    case GridLayoutShelf:
        draw_shelves(g, c);
        break;
    default:
        draw_grid(g, c, 2, 24, 25);
        break;
    }
    if(g->announce) { /* the layout's name in the corner, until the next key */
        char text[16];
        snprintf(
            text,
            sizeof(text),
            "%s %u/%u",
            layouts[g->layout].name,
            g->layout + 1u,
            (unsigned)GridLayoutCount);
        draw_tag(c, text);
    }
}
