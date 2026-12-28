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
    [GridLayoutFlow] = {"Flow", 0, 0, false},
#if GRID_MORE_LAYOUTS
    [GridLayoutDock] = {"Dock", 0, 0, false},
    [GridLayoutRing] = {"Ring", 0, 0, false},
    [GridLayoutTiles] = {"Tiles", 3, 2, false},
    [GridLayoutPages] = {"Pages", 4, 2, false},
#endif
};

static const char* const mark_names[GridMarkCount] =
    {"Filled", "Outline", "Dots", "Corners", "Lift"};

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

/* ---- the settings page ---------------------------------------------------- */

enum {
    SetLayout,
    SetMark,
    SetRows
};

static uint8_t wrap(int value, int count) {
    return (uint8_t)((value % count + count) % count);
}

/* Up and down pick a row, left and right change it at once; OK or Back close the page */
static GridResult settings_key(Grid* g, GridKey key, GridPress press) {
    if(key == GridOk || key == GridBack) {
        if(press == GridShort) g->settings = false;
        return GridNothing;
    }
    if(press == GridLong) return GridNothing;
    int step = key == GridLeft || key == GridUp ? -1 : 1;
    if(key == GridUp || key == GridDown) {
        g->setting = wrap(g->setting + step, SetRows);
        return GridNothing;
    }
    if(g->setting == SetLayout) {
        g->layout = wrap(g->layout + step, GridLayoutCount);
        if(g->cell_count) show(g, g->at);
    } else {
        g->mark = wrap(g->mark + step, GridMarkCount);
    }
    return GridChanged;
}

GridResult grid_key(Grid* g, GridKey key, GridPress press) {
    if(g->settings) return settings_key(g, key, press);
    if(key == GridBack) {
        if(press == GridShort) return GridExit;
        if(press == GridLong) {
            g->settings = true;
            g->setting = SetLayout;
        }
        return GridNothing;
    }
    if(!g->cell_count) return GridNothing;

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
#if GRID_MORE_LAYOUTS
    case GridLayoutDock:
    case GridLayoutRing:
#endif
    case GridLayoutCover: /* across by app, up and down by folder */
    case GridLayoutShelf:
    case GridLayoutFlow:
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

static GridBlit blit;

void grid_set_blit(GridBlit fast) {
    blit = fast;
}

/* a 10x10 icon, enlarged, in the colour already set (white over a highlight) */
static void draw_icon(Canvas* c, const uint8_t* icon, int x, int y, int scale, bool white) {
    if(blit && blit(c, icon, x, y, scale, white)) return;
    for(int row = 0; row < 10; row++) {
        for(int col = 0; col < 10; col++) {
            if(!(icon[row * 2 + col / 8] >> (col % 8) & 1)) continue;
            canvas_draw_box(c, x + col * scale, y + row * scale, (size_t)scale, (size_t)scale);
        }
    }
}

static bool lit(const uint8_t* icon, int row, int col) {
    return row >= 0 && row < 10 && col >= 0 && col < 10 &&
           (icon[row * 2 + col / 8] >> (col % 8) & 1);
}

/* the icon with a white ring around it, so that it reads over the dotted mark */
static void draw_haloed(Canvas* c, const uint8_t* icon, int x, int y, int scale) {
    canvas_set_color(c, ColorWhite);
    draw_icon(c, icon, x - 1, y, scale, true);
    draw_icon(c, icon, x + 1, y, scale, true);
    draw_icon(c, icon, x, y - 1, scale, true);
    draw_icon(c, icon, x, y + 1, scale, true);
    canvas_set_color(c, ColorBlack);
    draw_icon(c, icon, x, y, scale, false);
}

/* What goes under the highlighted app in a w x h box. True when the app is then
 * drawn in white, on the filled mark; the colour is left set for it. */
static bool mark_under(const Grid* g, Canvas* c, int x, int y, int w, int h, int r) {
    if(g->mark == GridMarkFill) {
        canvas_draw_rbox(c, x, y, (size_t)w, (size_t)h, (size_t)r);
        canvas_set_color(c, ColorWhite);
        return true;
    }
    if(g->mark == GridMarkDots &&
       (w < 16 || h < 16)) { /* too small for a pattern: a dotted edge */
        for(int xx = x; xx < x + w; xx += 2) {
            canvas_draw_dot(c, xx, y);
            canvas_draw_dot(c, xx, y + h - 1);
        }
        for(int yy = y + 2; yy < y + h - 1; yy += 2) {
            canvas_draw_dot(c, x, yy);
            canvas_draw_dot(c, x + w - 1, yy);
        }
    } else if(g->mark == GridMarkDots) {
        for(int yy = y + 1; yy < y + h - 1; yy++) {
            for(int xx = x + 1 + (yy + x + 1) % 2; xx < x + w - 1; xx += 2)
                canvas_draw_dot(c, xx, yy);
        }
    }
    return false;
}

/* what goes over it, once it is drawn */
static void mark_over(const Grid* g, Canvas* c, int x, int y, int w, int h, int r) {
    int t = w >= 16 && h >= 16 ? 2 : 1; /* line weight */
    canvas_set_color(c, ColorBlack);
    if(g->mark == GridMarkOutline) {
        canvas_draw_rframe(c, x, y, (size_t)w, (size_t)h, (size_t)r);
        if(t > 1)
            canvas_draw_rframe(
                c, x + 1, y + 1, (size_t)(w - 2), (size_t)(h - 2), (size_t)(r > 1 ? r - 1 : r));
    } else if(g->mark == GridMarkCorners) {
        int k = t > 1 ? 5 : 3;
        canvas_draw_box(c, x, y, (size_t)k, (size_t)t);
        canvas_draw_box(c, x, y, (size_t)t, (size_t)k);
        canvas_draw_box(c, x + w - k, y, (size_t)k, (size_t)t);
        canvas_draw_box(c, x + w - t, y, (size_t)t, (size_t)k);
        canvas_draw_box(c, x, y + h - t, (size_t)k, (size_t)t);
        canvas_draw_box(c, x, y + h - k, (size_t)t, (size_t)k);
        canvas_draw_box(c, x + w - k, y + h - t, (size_t)k, (size_t)t);
        canvas_draw_box(c, x + w - t, y + h - k, (size_t)t, (size_t)k);
    } else if(g->mark == GridMarkLift) { /* a bar beneath: thin under a line of text */
        int bar = h >= 16 || w < 16 ? 2 : 1, inset = w < 16 ? 1 : 3;
        canvas_draw_box(c, x + inset, y + h - bar, (size_t)(w - 2 * inset), (size_t)bar);
    }
}

/* how far the Lift mark raises the app */
static int lift(const Grid* g, bool on, int scale) {
    return on && g->mark == GridMarkLift ? (scale > 1 ? 2 : 1) : 0;
}

/* an app's icon in a square cell, with the highlight if it is the current one */
static void draw_cell(const Grid* g, Canvas* c, uint16_t cell, int x, int y, int scale) {
    const GridItem* it = &g->items[g->cells[cell]];
    int margin = scale > 1 ? 2 : 1, size = 10 * scale + 2 * margin, r = scale > 1 ? 3 : 1;
    bool on = cell == g->at, white = on && mark_under(g, c, x, y, size, size, r);
    int ix = x + margin, iy = y + margin - lift(g, on, scale);
    if(on && g->mark == GridMarkDots)
        draw_haloed(c, it->icon, ix, iy, scale);
    else
        draw_icon(c, it->icon, ix, iy, scale, white);
    /* a corner mark on pinned apps where they also appear in their own folder */
    if(it->pinned && cell >= g->first[SectionPinned + 1]) {
        if(scale > 1)
            canvas_draw_box(c, x + size - 4, y + 1, 3, 3);
        else
            canvas_draw_box(c, x + size - 2, y, 2, 2);
    }
    if(on) mark_over(g, c, x, y, size, size, r);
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

/* steps a long name waits for at its start and at its end */
#define NAME_WAIT 4
static bool name_moves; /* this frame showed part of a long highlighted name */

/* the name of an app, cut to fit a width */
static void fit_name(Canvas* c, const char* name, char* out, size_t size, int width) {
    strncpy(out, name, size - 1);
    out[size - 1] = 0;
    for(size_t n = strlen(out); n && canvas_string_width(c, out) > width; n--)
        out[n - 1] = 0;
}

/* The part of an app's name that fits `width`, in `out` (GRID_NAME long). Other apps' names
 * are cut short. The highlighted one, when too long, waits, moves on a letter a step until its
 * end shows, waits, and starts again; the result is then true. */
static bool name_part(const Grid* g, Canvas* c, const char* name, bool on, int width, char* out) {
    size_t from = 0;
    bool moving = on && canvas_string_width(c, name) > width;
    if(moving) {
        size_t last = 0, len = strlen(name); /* the first letter the rest fits from */
        while(last < len && canvas_string_width(c, name + last) > width)
            last++;
        unsigned at = g->scroll % (unsigned)(2 * NAME_WAIT + last);
        from = at <= NAME_WAIT ? 0 : at - NAME_WAIT;
        if(from > last) from = last;
        name_moves = true;
    }
    fit_name(c, name + from, out, GRID_NAME, width);
    return moving;
}

/* an app's name in the room from x to x + width, in the font set; a moving one from the left,
 * so that it does not wobble from side to side */
static void draw_name(
    const Grid* g,
    Canvas* c,
    const char* name,
    bool on,
    int x,
    int y,
    int width,
    Align align) {
    char part[GRID_NAME];
    if(name_part(g, c, name, on, width, part)) align = AlignLeft;
    int at = align == AlignCenter ? x + width / 2 : align == AlignRight ? x + width : x;
    canvas_draw_str_aligned(c, at, y, align, AlignBottom, part);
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
    const char* section = section_name(g, section_of(g, g->at));
    canvas_set_font(c, FontSecondary);
    int room = 128 - canvas_string_width(c, section) - 9 - 3; /* up to the tag, and a gap */
    canvas_set_font(c, FontPrimary);
    draw_name(g, c, g->items[g->cells[g->at]].name, true, 1, 10, room, AlignLeft);
    draw_tag(c, section);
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
    canvas_draw_str_aligned(c, 125, 9, AlignRight, AlignBottom, text);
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

/* the folder's name on the left of the top line, where the highlight is on the right */
static void draw_heading(const Grid* g, Canvas* c) {
    char text[16];
    canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, 1, 7, section_name(g, section_of(g, g->at)));
    position(g, text, sizeof(text));
    canvas_draw_str_aligned(c, 127, 7, AlignRight, AlignBottom, text);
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

#if GRID_MORE_LAYOUTS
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
#endif

/* the settings page: the layout and how the highlight looks */
static void draw_settings(const Grid* g, Canvas* c) {
    static const char* const labels[SetRows] = {"Layout", "Highlight"};
    canvas_set_font(c, FontSecondary);
    canvas_draw_box(c, 0, 0, 128, 11);
    canvas_set_color(c, ColorWhite);
    canvas_draw_str(c, 3, 9, "Settings");
    canvas_draw_str_aligned(c, 125, 9, AlignRight, AlignBottom, "OK: done");
    canvas_set_color(c, ColorBlack);
    for(uint8_t i = 0; i < SetRows; i++) {
        const char* value = i == SetLayout ? layouts[g->layout].name : mark_names[g->mark];
        int y = 12 + i * 10;
        if(i == g->setting) {
            canvas_draw_rbox(c, 0, y, 128, 10, 2);
            canvas_set_color(c, ColorWhite);
            canvas_draw_str(c, 70, y + 8, "<");
            canvas_draw_str_aligned(c, 125, y + 8, AlignRight, AlignBottom, ">");
        }
        canvas_draw_str(c, 4, y + 8, labels[i]);
        canvas_draw_str_aligned(c, 119, y + 8, AlignRight, AlignBottom, value);
        canvas_set_color(c, ColorBlack);
    }
}

static void draw_page(const Grid* g, Canvas* c) {
    if(g->settings) {
        draw_settings(g, c);
        return;
    }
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
    case GridLayoutFlow:
        draw_flow(g, c);
        break;
#if GRID_MORE_LAYOUTS
    case GridLayoutDock:
        draw_dock(g, c);
        break;
    case GridLayoutRing:
        draw_ring(g, c);
        break;
    case GridLayoutTiles:
        draw_tiles(g, c);
        break;
    case GridLayoutPages:
        draw_pages(g, c);
        break;
#endif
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
}

bool grid_draw(const Grid* g, Canvas* c) {
    name_moves = false;
    canvas_clear(c);
    canvas_set_color(c, ColorBlack);
    draw_page(g, c);
    return name_moves;
}
