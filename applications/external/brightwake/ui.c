// The lists and the help, in the Flipper's own fonts. Needs only the canvas, so tools/preview.c can draw them on
// the Mac.
#include "ui.h"
#include <stdio.h>
#include <string.h>

bool ui_is_list(int ui) {
    return ui >= UI_PAGES && ui != UI_MAP && ui != UI_SHIPS;
}

void ui_make(Page* p, const Game* g) {
    memset(p, 0, sizeof(*p));
    p->ui = g->ui;
    if(!ui_is_list(g->ui)) return;
    screen_head(g, p->title, p->right);
    if(g->ui == UI_HELP) {
        for(p->rows = 0; p->rows < PAGE_ROWS; p->rows++)
            snprintf(
                p->row[p->rows].label, sizeof(p->row[0].label), "%s", HELP[g->help][p->rows + 1]);
        return;
    }
    p->feet = screen_foot(g, p->foot[0], p->foot[1]);
    if(g->msg_t > 0) {
        if(!p->feet) p->feet = 1;
        p->msg = true;
        snprintf(p->foot[p->feet - 1], sizeof(p->foot[0]), "%s", g->msg);
    }
    int room = 5 - p->feet;
    p->total = screen_rows(g);
    p->sel = g->cursor;
    p->top = p->total <= room || g->cursor < room / 2 ? 0 : g->cursor - room / 2;
    if(p->total > room && p->top > p->total - room) p->top = p->total - room;
    p->rows = p->total < room ? p->total : room;
    for(int i = 0; i < p->rows; i++)
        screen_row(g, p->top + i, &p->row[i]);
}

// Right aligned; tabs split it into columns, the last at the edge.
static void columns(Canvas* c, int y, const char* s) {
    static const uint8_t AT[3] = {76, 97, 120};
    char part[20];
    int n = 1;
    for(const char* q = s; *q; q++)
        n += *q == '\t';
    for(int i = 3 - n; i < 3 && i >= 0; i++) {
        size_t k = 0;
        for(; *s && *s != '\t'; s++)
            if(k < sizeof(part) - 1) part[k++] = *s;
        part[k] = 0;
        if(*s) s++;
        canvas_draw_str_aligned(c, AT[i], y, AlignRight, AlignBottom, part);
    }
}

void ui_draw(Canvas* c, const Page* p) {
    canvas_set_color(c, ColorWhite);
    canvas_draw_box(c, 0, 0, 128, 64);
    canvas_set_color(c, ColorBlack);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 3, 10, p->title);
    canvas_set_font(c, FontSecondary);
    if(p->right[0]) columns(c, 10, p->right);
    canvas_draw_line(c, 0, 12, 127, 12);
    if(p->ui == UI_HELP) {
        for(int i = 0; i < p->rows; i++)
            canvas_draw_str(c, 3, 21 + i * 8 + (i > 0), p->row[i].label);
        return;
    }
    for(int i = 0; i < p->rows; i++) {
        int y = 14 + i * 10;
        if(p->top + i == p->sel) {
            canvas_draw_rbox(c, 1, y, 122, 10, 2);
            canvas_set_color(c, ColorWhite);
        }
        canvas_draw_str(c, 4, y + 8, p->row[i].label);
        if(p->row[i].value[0]) columns(c, y + 8, p->row[i].value);
        canvas_set_color(c, ColorBlack);
    }
    int room = 5 - p->feet, tall = room * 10;
    if(p->total > room) { // where in the list this is
        int h = tall * room / p->total;
        canvas_draw_box(c, 126, 14 + (tall - h) * p->top / (p->total - room), 2, h);
    }
    if(!p->feet) return;
    int y = 64 - p->feet * 9 - 1;
    canvas_draw_line(c, 0, y, 127, y);
    for(int i = 0; i < p->feet; i++) {
        int base = 63 - (p->feet - 1 - i) * 9;
        bool news = p->msg && i == p->feet - 1;
        if(news) {
            canvas_draw_box(c, 0, base - 8, 128, 9);
            canvas_set_color(c, ColorWhite);
        }
        canvas_draw_str(c, 3, base, p->foot[i]);
        canvas_set_color(c, ColorBlack);
    }
}
