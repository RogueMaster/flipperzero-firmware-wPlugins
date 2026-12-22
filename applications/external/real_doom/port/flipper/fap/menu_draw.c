// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
// flipper-doom: the game's menu (platform/fz_menu.h) over its frame, in the
// loader's font: dark letters with a light outline, readable on any wall.
// No firmware calls, so it builds on a PC too (menu preview). ui.c includes
// it, sharing the font (one copy in the app's RAM).

#include "menu_draw.h"

#include <string.h>

#include "../../platform/fz_graymap.h"
#include "ui_res.h"

#define LINE   9 // pixels from one line to the next: the font's 7 and the outline's 2
#define TOP    11 // the first item, under the title
#define ROWS   ((64 - TOP) / LINE)
#define MARGIN 9 // left of the items: the cursor goes there
#define RIGHT  117 // the values end here (the view is 120 wide)

static int menu_glyph(char c) {
    if(c >= 'a' && c <= 'z') c -= 'a' - 'A';
    return c >= UI_FONT_FIRST && c <= UI_FONT_LAST ? c - UI_FONT_FIRST : -1;
}

static int menu_text_width(const char* s, size_t n) {
    int w = 0;
    for(size_t i = 0; i < n && s[i]; i++)
        w += menu_glyph(s[i]) < 0 ? UI_FONT_SPACE : ui_font_width[menu_glyph(s[i])];
    return w;
}

// marked as the menu's (FZ_MENU_OVERLAY): the next view leaves it (a 4-bit
// frame has no marks: the menu is drawn into each)
static void menu_put(uint8_t* frame, int x, int y, uint8_t level) {
    if(x >= 0 && x < 128 && y >= 0 && y < 64)
#if defined FZ_FRAME4
        fz_frame_put(frame, x, y, level);
#else
        frame[y * 128 + x] = level | FZ_MENU_OVERLAY;
#endif
}

// n characters of s at x, y: the outline (light) first, then the letters
static void menu_text(uint8_t* frame, uint8_t period, int x, int y, const char* s, size_t n) {
    for(int pass = 0; pass < 2; pass++) {
        int cx = x;
        for(size_t i = 0; i < n && s[i]; i++) {
            const int g = menu_glyph(s[i]);
            if(g < 0) {
                cx += UI_FONT_SPACE;
                continue;
            }
            // above[], here and below: the glyph's rows; the outline is what
            // is next to any of them, each of its pixels put once
            const uint32_t wide = (1u << ui_font_width[g]) - 1;
            uint32_t above = 0, here = 0;
            for(int r = -1; r <= UI_FONT_H; r++) {
                const uint32_t below = r + 1 < UI_FONT_H ? ui_font[g * UI_FONT_H + r + 1] & wide :
                                                           0;
                const uint32_t near = above | here | below;
                uint32_t bits = pass ? here << 1 : near | near << 1 | near << 2; // (bit 0: x - 1)
                for(int x = cx - 1; bits; bits >>= 1, x++)
                    if(bits & 1) menu_put(frame, x, y + r, pass ? period : 0);
                above = here;
                here = below;
            }
            cx += ui_font_width[g];
        }
    }
}

static void menu_text_center(uint8_t* frame, uint8_t period, int y, const char* s, size_t n) {
    menu_text(frame, period, (120 - menu_text_width(s, n)) / 2, y, s, n);
}

// a message: its lines, wrapped at words to the view's width, centred
static void menu_message(uint8_t* frame, uint8_t period, const char* s) {
    const char* lines[8];
    size_t len[8];
    int count = 0;
    while(*s && count < 8) {
        size_t n = 0, fit = 0;
        while(s[n] && s[n] != '\n') {
            n++;
            if((!s[n] || s[n] == ' ' || s[n] == '\n') && menu_text_width(s, n) <= 116) fit = n;
            if(menu_text_width(s, n) > 116) break;
        }
        if(!fit) fit = n; // a word longer than the line
        lines[count] = s;
        len[count++] = fit;
        s += fit;
        while(*s == ' ')
            s++;
        if(*s == '\n') s++;
    }
    int y = (64 - count * LINE) / 2 + 1;
    for(int i = 0; i < count; i++, y += LINE)
        menu_text_center(frame, period, y, lines[i], len[i]);
}

// Doom's logo (60x29, 4 bits a pixel, 0 transparent, 1 dark .. 15 light)
// h pixels tall, centred in the view, the nearest pixel of the image each:
// like the letters, a light outline first, then the logo, its grays
// stretched darker (its own mid grays sank into the walls')
static void menu_logo(uint8_t* frame, uint8_t period, const uint8_t* logo, int h) {
    const int w = MENU_LOGO_W * h / MENU_LOGO_H, x0 = (120 - w) / 2;
    // a row's outline after the next row is known, the logo's own pixels over
    // it, never under a later outline: the rows one behind
    uint64_t above = 0, here = 0;
    for(int y = -1; y <= h; y++) {
        uint64_t below = 0;
        if(y + 1 < h) {
            const uint8_t* row = logo + ((y + 1) * MENU_LOGO_H / h) * ((MENU_LOGO_W + 1) / 2);
            for(int x = 0; x < w; x++) {
                const int sx = x * MENU_LOGO_W / w;
                if((row[sx >> 1] >> ((sx & 1) * 4)) & 15) below |= 1ull << x;
            }
        }
        const uint64_t near = above | here | below;
        const uint8_t* row = logo + (y * MENU_LOGO_H / h) * ((MENU_LOGO_W + 1) / 2);
        for(int x = -1; x <= w; x++) {
            if(x >= 0 && x < w && (here >> x & 1)) {
                const int sx = x * MENU_LOGO_W / w;
                const int level = (15 - ((row[sx >> 1] >> ((sx & 1) * 4)) & 15)) * period / 9;
                menu_put(frame, x0 + x, y, level > period ? period : level);
            } else if((near << 1 | near << 2 | near << 3) >> (x + 2) & 1)
                menu_put(frame, x0 + x, y, 0);
        }
        above = here;
        here = below;
    }
}

void menu_draw(uint8_t* frame, uint8_t period, const fz_menu_t* m, const uint8_t* logo) {
    if(m->message) {
        menu_message(frame, period, m->message);
        return;
    }
    if(m->hud) {
        // the game's message at the top left, wrapped at words: up to three
        // lines (the longest, the keys' "You need a ... key to open this door")
        const char* s = m->hud;
        for(int y = 1; *s && y < 3 * LINE; y += LINE) {
            size_t n = 0, fit = 0;
            while(s[n]) {
                n++;
                if((!s[n] || s[n] == ' ') && menu_text_width(s, n) <= 116) fit = n;
                if(menu_text_width(s, n) > 116) break;
            }
            if(!fit) fit = n;
            menu_text(frame, period, 2, y, s, fit);
            s += fit;
            while(*s == ' ')
                s++;
        }
        return;
    }

    // The main menu: the logo above, smaller the lower the item picked, so
    // that it shows with the items above it. Else the title.
    int top = TOP, rows = ROWS, first;
    if(m->logo && logo) {
        int h = MENU_LOGO_H - m->cursor * 4;
        if(h < 12) h = 0; // too small to read: none
        if(h) menu_logo(frame, period, logo, h);
        top = h ? h + 3 : 2;
        rows = (64 - top) / LINE;
        first = m->cursor - rows + 1;
    } else {
        if(m->title) menu_text_center(frame, period, 1, m->title, strlen(m->title));
        // the rows around the cursor when there are more items than rows
        first = m->cursor - ROWS / 2;
    }
    if(first > m->count - rows) first = m->count - rows;
    if(first < 0) first = 0;
    for(int i = first; i < m->count && i < first + rows; i++) {
        const int y = top + (i - first) * LINE;
        if(i == m->cursor) menu_text(frame, period, 2, y, ">", 1);
        if(m->item[i]) menu_text(frame, period, MARGIN, y, m->item[i], strlen(m->item[i]));
        if(m->value[i][0])
            menu_text(
                frame,
                period,
                RIGHT - menu_text_width(m->value[i], 4),
                y,
                m->value[i],
                strlen(m->value[i]));
    }
}
