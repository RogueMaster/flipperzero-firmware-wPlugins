#include "render.h"

#include <stdio.h>
#include <string.h>

static const char* const mark_names[GridMarkCount] =
    {"Filled", "Outline", "Dots", "Corners", "Lift"};

/* ---- drawing ------------------------------------------------------------- */

static GridBlit blit;

void grid_set_blit(GridBlit fast) {
    blit = fast;
}

/* a 10x10 icon, enlarged, in the colour already set (white over a highlight) */
void draw_icon(Canvas* c, const uint8_t* icon, int x, int y, int scale, bool white) {
    if(blit && blit(c, icon, x, y, scale, white)) return;
    for(int row = 0; row < 10; row++) {
        for(int col = 0; col < 10; col++) {
            if(!(icon[row * 2 + col / 8] >> (col % 8) & 1)) continue;
            canvas_draw_box(c, x + col * scale, y + row * scale, (size_t)scale, (size_t)scale);
        }
    }
}

bool lit(const uint8_t* icon, int row, int col) {
    return row >= 0 && row < 10 && col >= 0 && col < 10 &&
           (icon[row * 2 + col / 8] >> (col % 8) & 1);
}

/* the icon with a white ring around it, so that it reads over the dotted mark */
void draw_haloed(Canvas* c, const uint8_t* icon, int x, int y, int scale) {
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
bool mark_under(const Grid* g, Canvas* c, int x, int y, int w, int h, int r) {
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
void mark_over(const Grid* g, Canvas* c, int x, int y, int w, int h, int r) {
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
int lift(const Grid* g, bool on, int scale) {
    return on && g->mark == GridMarkLift ? (scale > 1 ? 2 : 1) : 0;
}

/* an app's icon in a square cell, with the highlight if it is the current one */
void draw_cell(const Grid* g, Canvas* c, uint16_t cell, int x, int y, int scale) {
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

void dots_across(Canvas* c, int x, int to, int y) {
    for(; x < to; x += 3)
        canvas_draw_dot(c, x, y);
}

void dots_down(Canvas* c, int x, int y, int to) {
    for(; y < to; y += 2)
        canvas_draw_dot(c, x, y);
}

/* steps a long name waits for at its start and at its end */
#define NAME_WAIT 4
static bool name_moves; /* this frame showed part of a long highlighted name */

/* the name of an app, cut to fit a width */
void fit_name(Canvas* c, const char* name, char* out, size_t size, int width) {
    strncpy(out, name, size - 1);
    out[size - 1] = 0;
    for(size_t n = strlen(out); n && canvas_string_width(c, out) > width; n--)
        out[n - 1] = 0;
}

/* The part of an app's name that fits `width`, in `out` (GRID_NAME long). Other apps' names
 * are cut short. The highlighted one, when too long, waits, moves on a letter a step until its
 * end shows, waits, and starts again; the result is then true. */
bool name_part(const Grid* g, Canvas* c, const char* name, bool on, int width, char* out) {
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
void draw_name(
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
void draw_top_bar(const Grid* g, Canvas* c) {
    const char* section = section_name(g, section_of(g, g->at));
    canvas_set_font(c, FontSecondary);
    int room = 128 - canvas_string_width(c, section) - 9 - 3; /* up to the tag, and a gap */
    canvas_set_font(c, FontPrimary);
    draw_name(g, c, g->items[g->cells[g->at]].name, true, 1, 10, room, AlignLeft);
    draw_tag(c, section);
}

void draw_scroll(Canvas* c, int y, int track, int at, int shown, int total) {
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
void position(const Grid* g, char* text, size_t size) {
    uint8_t s = section_of(g, g->at);
    snprintf(
        text, size, "%u/%u", (unsigned)(g->at - g->first[s] + 1), (unsigned)section_size(g, s));
}

/* the folder's name on the left of the top line, where the highlight is on the right */
void draw_heading(const Grid* g, Canvas* c) {
    char text[16];
    canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, 1, 7, section_name(g, section_of(g, g->at)));
    position(g, text, sizeof(text));
    canvas_draw_str_aligned(c, 127, 7, AlignRight, AlignBottom, text);
}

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
        const char* value = i == SetLayout ? grid_layouts[g->layout].name : mark_names[g->mark];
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
    grid_layouts[g->layout].draw(g, c);
}

bool grid_draw(const Grid* g, Canvas* c) {
    name_moves = false;
    canvas_clear(c);
    canvas_set_color(c, ColorBlack);
    draw_page(g, c);
    return name_moves;
}
