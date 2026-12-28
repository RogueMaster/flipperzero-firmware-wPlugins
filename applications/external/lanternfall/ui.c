// Duskwick for Flipper Zero: menus and dialogue, in the Flipper's own fonts. Needs only the canvas, so
// tools/preview.c can draw the same screens on the host.
#include "ui.h"
#include <stdio.h>
#include <string.h>

#define WRAP_W     120
#define PAGE_LINES 3

// Word-wraps text to WRAP_W pixels in the current font. Fills starts/lens, returns line count.
static int wrap(Canvas* c, const char* t, uint16_t* starts, uint8_t* lens, int max) {
    int n = 0, i = 0, len = (int)strlen(t);
    char buf[64];
    while(i < len && n < max) {
        while(t[i] == ' ')
            i++;
        int best = 0, j = i;
        while(j <= len) {
            if(j == len || t[j] == ' ') {
                int l = j - i;
                if(l >= (int)sizeof(buf)) break;
                memcpy(buf, t + i, l);
                buf[l] = 0;
                if(canvas_string_width(c, buf) > WRAP_W && best) break;
                best = l;
                if(j == len) break;
            }
            j++;
        }
        if(!best) best = len - i < 24 ? len - i : 24;
        starts[n] = i, lens[n] = best, n++;
        i += best;
    }
    return n;
}

static void talk_box(Canvas* c, Game* g) {
    canvas_set_color(c, ColorWhite);
    canvas_draw_box(c, 0, 20, 128, 44);
    canvas_set_color(c, ColorBlack);
    canvas_draw_rframe(c, 0, 20, 128, 44, 3);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 4, 30, g->dlg_name);
    canvas_draw_line(c, 4, 32, 4 + canvas_string_width(c, g->dlg_name), 32);
    canvas_set_font(c, FontSecondary);
}

// The hero's answers, in the box the question was in.
static void draw_choice(Canvas* c, Game* g) {
    talk_box(c, g);
    for(int i = 0; i < g->opt_n; i++) {
        int y = 34 + i * 9;
        if(i == g->cursor) {
            canvas_draw_rbox(c, 2, y, 124, 9, 2);
            canvas_set_color(c, ColorWhite);
        }
        canvas_draw_str(c, 6, y + 7, g->opt_lbl[i]);
        canvas_set_color(c, ColorBlack);
    }
}

static void draw_talk(Canvas* c, Game* g) {
    canvas_set_font(c, FontSecondary);
    // Measuring every word takes some 25 ms on the Flipper, so a passage is wrapped once and kept.
    static uint16_t st[28];
    static uint8_t ln[28];
    static uint32_t held;
    static int n;
    uint32_t key = 5381;
    for(const char* p = g->dlg_text; *p; p++)
        key = key * 33 + (uint8_t)*p;
    if(key != held) n = wrap(c, g->dlg_text, st, ln, 28), held = key;
    g->dlg_pages = (n + PAGE_LINES - 1) / PAGE_LINES;
    if(g->dlg_pages < 1) g->dlg_pages = 1;
    if(g->dlg_page >= g->dlg_pages) g->dlg_page = g->dlg_pages - 1;
    talk_box(c, g);
    char buf[64];
    for(int k = 0; k < PAGE_LINES; k++) {
        int li = g->dlg_page * PAGE_LINES + k;
        if(li >= n) break;
        int l = ln[li] < sizeof(buf) - 1 ? ln[li] : (int)sizeof(buf) - 1;
        memcpy(buf, g->dlg_text + st[li], l);
        buf[l] = 0;
        canvas_draw_str(c, 4, 41 + k * 9, buf);
    }
    if((g->tick / 6) & 1) { // "more" arrow
        if(g->dlg_page + 1 < g->dlg_pages || g->opt_n)
            canvas_draw_triangle(c, 121, 59, 5, 3, CanvasDirectionTopToBottom);
        else
            canvas_draw_disc(c, 122, 58, 1);
    }
}

static void draw_list(Canvas* c, Game* g) {
    bool pause = g->ui == UI_PAUSE, select = g->ui != UI_HERO;
    int n = game_menu(g, -1, NULL, 0);
    int x = pause ? 30 : 0, w = pause ? 68 : 128, rows = 5, y0 = 0, h = 64;
    canvas_set_color(c, ColorWhite);
    canvas_draw_box(c, x, y0, w, h);
    canvas_set_color(c, ColorBlack);
    canvas_draw_rframe(c, x, y0, w, h, 3);
    canvas_set_font(c, FontPrimary);
    char buf[48];
    if(g->ui == UI_SHOP)
        snprintf(buf, sizeof(buf), "Merchant   %dc", g->coins);
    else
        snprintf(buf, sizeof(buf), "%s", game_menu_title(g));
    canvas_draw_str_aligned(c, x + w / 2, y0 + 3, AlignCenter, AlignTop, buf);
    canvas_draw_line(c, x + 3, y0 + 13, x + w - 4, y0 + 13);
    canvas_set_font(c, FontSecondary);
    int top = g->cursor - rows + 1;
    if(top < 0) top = 0;
    if(top > n - rows) top = n - rows > 0 ? n - rows : 0;
    for(int k = 0; k < rows && top + k < n; k++) {
        int i = top + k, y = y0 + 16 + k * 9;
        game_menu(g, i, buf, sizeof(buf));
        if(select && i == g->cursor) {
            canvas_draw_rbox(c, x + 2, y, w - 4, 9, 2);
            canvas_set_color(c, ColorWhite);
        }
        char* tab = strchr(buf, '\t'); // "label\tvalue": the value sits on the right
        if(tab) {
            *tab = 0;
            canvas_draw_str_aligned(c, x + w - 6, y + 7, AlignRight, AlignBottom, tab + 1);
        }
        canvas_draw_str(c, x + 5, y + 7, buf);
        canvas_set_color(c, ColorBlack);
    }
    if(n > rows) { // scroll bar
        int bh = (h - 18) * rows / n, by = y0 + 16 + (h - 18 - bh) * top / (n - rows);
        canvas_draw_box(c, x + w - 3, by, 1, bh);
    }
}

void ui_draw(Canvas* c, Game* g) {
    switch(g->ui) {
    case UI_TALK:
        draw_talk(c, g);
        break;
    case UI_CHOICE:
        draw_choice(c, g);
        break;
    case UI_PAUSE:
    case UI_BAG:
    case UI_HERO:
    case UI_SHOP:
    case UI_BOARD:
    case UI_BENCH:
    case UI_JOURNAL:
    case UI_SETTINGS:
        draw_list(c, g);
        break;
    }
}
