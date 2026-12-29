#include "grid_internal.h"

#include <stdlib.h>
#include <string.h>

/* ---- sections and rows --------------------------------------------------- */

uint8_t section_count(const Grid* g) {
    return (uint8_t)(SectionFolders + g->group_count);
}

const char* section_name(const Grid* g, uint8_t section) {
    if(section == SectionPinned) return "Pinned";
    if(section == SectionRecent) return "Recent";
    return g->groups[section - SectionFolders];
}

uint16_t section_size(const Grid* g, uint8_t section) {
    return (uint16_t)(g->first[section + 1] - g->first[section]);
}

uint8_t section_of(const Grid* g, uint16_t cell) {
    uint8_t s = 0;
    while(g->first[s + 1] <= cell)
        s++;
    return s;
}

/* the next section that has apps in it, going round at the ends */
uint8_t section_beside(const Grid* g, uint8_t section, int step) {
    uint8_t n = section_count(g);
    do {
        section = (uint8_t)((section + n + step) % n);
    } while(!section_size(g, section));
    return section;
}

uint16_t rows_for(const Grid* g, uint16_t cells) {
    uint8_t cols = grid_layouts[g->layout].cols;
    return (uint16_t)((cells + cols - 1) / cols);
}

uint16_t row_count(const Grid* g) {
    if(grid_layouts[g->layout].joined) return rows_for(g, g->cell_count);
    uint16_t rows = 0;
    for(uint8_t s = 0; s < section_count(g); s++)
        rows = (uint16_t)(rows + rows_for(g, section_size(g, s)));
    return rows;
}

uint16_t row_of(const Grid* g, uint16_t cell) {
    uint8_t cols = grid_layouts[g->layout].cols;
    if(grid_layouts[g->layout].joined) return cell / cols;
    uint16_t rows = 0;
    uint8_t section = section_of(g, cell);
    for(uint8_t s = 0; s < section; s++)
        rows = (uint16_t)(rows + rows_for(g, section_size(g, s)));
    return (uint16_t)(rows + (cell - g->first[section]) / cols);
}

/* `row` has to exist */
Row row_at(const Grid* g, uint16_t row) {
    uint8_t s = 0, cols = grid_layouts[g->layout].cols;
    uint16_t from = 0, to = g->cell_count;
    if(!grid_layouts[g->layout].joined) {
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
    uint8_t fit = grid_layouts[g->layout].rows;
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
    if(grid_layouts[g->layout].cols) g->top = row_of(g, g->first[section]);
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
    if(grid_layouts[g->layout].cols) place->below_top = (uint8_t)(row_of(g, g->at) - g->top);
}

void grid_return(Grid* g, const GridPlace* place) {
    for(uint8_t s = 0; place->file[0] && s < section_count(g); s++) {
        if(strcmp(section_name(g, s), place->section)) continue;
        for(uint16_t c = g->first[s]; c < g->first[s + 1]; c++) {
            if(strncmp(g->items[g->cells[c]].file, place->file, GRID_FILE)) continue;
            if(grid_layouts[g->layout].cols) {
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
    const GridLayoutSpec* spec = &grid_layouts[g->layout];
    switch(spec->navigation) {
    case NavVertical: /* up and down by app, across by folder */
        if(!across) {
            if(spec->cols)
                step_row(g, step);
            else
                step_cell(g, step);
        } else if(press != GridLong) {
            if(step < 0)
                back_section(g);
            else
                next_section(g, step);
        }
        break;
    case NavHorizontal: /* across by app, up and down by folder */
        if(press == GridLong) break;
        if(across)
            step_cell(g, step);
        else
            next_section(g, step);
        break;
    case NavGrid: /* grids: holding up or down strides over whole sections */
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
