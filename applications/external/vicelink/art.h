#pragma once
#include <gui/gui.h>

// Small uppercase Cyrillic for firmwares without a Cyrillic UI font. Each row is 5 bits.
static const uint8_t letters[][7] = {
    {14, 17, 17, 31, 17, 17, 17}, {31, 16, 16, 30, 17, 17, 30}, {30, 17, 17, 30, 17, 17, 30},
    {31, 16, 16, 16, 16, 16, 16}, {7, 9, 9, 9, 9, 31, 17},      {31, 16, 16, 30, 16, 16, 31},
    {21, 21, 21, 14, 21, 21, 21}, {14, 17, 1, 6, 1, 17, 14},    {17, 17, 19, 21, 25, 17, 17},
    {10, 4, 17, 19, 21, 25, 17},  {17, 18, 20, 24, 20, 18, 17}, {7, 9, 9, 9, 9, 9, 17},
    {17, 27, 21, 21, 17, 17, 17}, {17, 17, 17, 31, 17, 17, 17}, {14, 17, 17, 17, 17, 17, 14},
    {31, 17, 17, 17, 17, 17, 17}, {30, 17, 17, 30, 16, 16, 16}, {14, 17, 16, 16, 16, 17, 14},
    {31, 4, 4, 4, 4, 4, 4},       {17, 17, 17, 15, 1, 17, 14},  {4, 14, 21, 21, 14, 4, 4},
    {17, 17, 10, 4, 10, 17, 17},  {18, 18, 18, 18, 18, 31, 1},  {17, 17, 17, 15, 1, 1, 1},
    {21, 21, 21, 21, 21, 21, 31}, {21, 21, 21, 21, 21, 31, 1},  {24, 8, 8, 14, 9, 9, 14},
    {17, 17, 17, 29, 21, 21, 29}, {16, 16, 16, 30, 17, 17, 30}, {14, 17, 1, 7, 1, 17, 14},
    {18, 21, 21, 29, 21, 21, 18}, {15, 17, 17, 15, 5, 9, 17},
};
static const uint8_t latin[][7] = {
    {14, 17, 17, 31, 17, 17, 17}, {30, 17, 17, 30, 17, 17, 30}, {14, 17, 16, 16, 16, 17, 14},
    {30, 17, 17, 17, 17, 17, 30}, {31, 16, 16, 30, 16, 16, 31}, {31, 16, 16, 30, 16, 16, 16},
    {14, 17, 16, 23, 17, 17, 14}, {17, 17, 17, 31, 17, 17, 17}, {14, 4, 4, 4, 4, 4, 14},
    {7, 2, 2, 2, 2, 18, 12},      {17, 18, 20, 24, 20, 18, 17}, {16, 16, 16, 16, 16, 16, 31},
    {17, 27, 21, 21, 17, 17, 17}, {17, 25, 25, 21, 19, 19, 17}, {14, 17, 17, 17, 17, 17, 14},
    {30, 17, 17, 30, 16, 16, 16}, {14, 17, 17, 17, 21, 18, 13}, {30, 17, 17, 30, 20, 18, 17},
    {15, 16, 16, 14, 1, 1, 30},   {31, 4, 4, 4, 4, 4, 4},       {17, 17, 17, 17, 17, 17, 14},
    {17, 17, 17, 17, 17, 10, 4},  {17, 17, 17, 21, 21, 21, 10}, {17, 17, 10, 4, 10, 17, 17},
    {17, 17, 10, 4, 4, 4, 4},     {31, 1, 2, 4, 8, 16, 31},
};
static void label(Canvas* c, int x, int y, const char* text) {
    const uint8_t* s = (const uint8_t*)text;
    while(*s && x <= 123) {
        bool cyr = *s == 0xd0 && s[1] >= 0x90 && s[1] <= 0xaf;
        if(cyr || (*s >= 'A' && *s <= 'Z')) {
            const uint8_t* glyph = cyr ? letters[s[1] - 0x90] : latin[*s - 65];
            for(int j = 0; j < 7; ++j)
                for(int i = 0; i < 5; ++i)
                    if(glyph[j] & (16 >> i)) canvas_draw_dot(c, x + i, y + j - 7);
            s += cyr ? 2 : 1;
        } else {
            if(*s != ' ') canvas_draw_glyph(c, x, y, *s);
            ++s;
        }
        x += 6;
    }
}
static void heart(Canvas* c, int x, int y) {
    canvas_draw_box(c, x + 1, y, 2, 1);
    canvas_draw_box(c, x + 4, y, 2, 1);
    canvas_draw_box(c, x, y + 1, 7, 2);
    for(int i = 1; i < 4; i++)
        canvas_draw_line(c, x + i, y + 2 + i, x + 6 - i, y + 2 + i);
}
// Two cat portraits: a long fringe and earrings, or cropped hair, shades and folded paws.
static void
    portrait(Canvas* c, int x, int y, bool lucia, bool happy, bool sad, bool asleep, uint32_t t) {
    y += (t / 780) % 2;
    bool blink = asleep || t % 4200 < 130;
    canvas_draw_rbox(c, x + 4, y + 4, 27, lucia ? 24 : 19, 7);
    for(int i = 0; i < 10; i++) {
        canvas_draw_line(c, x + 5, y + i, x + 5 + i, y + i);
        canvas_draw_line(c, x + 29 - i, y + i, x + 29, y + i);
    }
    canvas_draw_rbox(c, x + 8, y + 18, 19, 12, 4);
    if(lucia) {
        canvas_draw_rbox(c, x + 2, y + 12, 6, 14, 2);
        canvas_draw_rbox(c, x + 27, y + 12, 6, 14, 2);
        canvas_draw_line(c, x + 3, y + 22, x, y + 26);
        canvas_draw_line(c, x + 31, y + 22, x + 34, y + 26);
    }
    canvas_set_color(c, ColorWhite);
    canvas_draw_rbox(c, x + 7, y + 7, 21, 14, 5);
    canvas_draw_line(c, x + 7, y + 3, x + 10, y + 6);
    canvas_draw_line(c, x + 27, y + 3, x + 24, y + 6);
    canvas_draw_rbox(c, x + 10, y + 23, 15, 6, 2);
    if(lucia) {
        canvas_draw_box(c, x + 4, y + 19, 2, 3);
        canvas_draw_box(c, x + 29, y + 19, 2, 3);
        canvas_draw_line(c, x + 13, y + 23, x + 21, y + 23);
    }
    canvas_set_color(c, ColorBlack);
    if(lucia) {
        for(int i = 0; i < 7; i++)
            canvas_draw_line(c, x + 7, y + 6 + i, x + 20 - 2 * i, y + 6 + i);
        canvas_draw_line(c, x + 22, y + 7, x + 27, y + 11);
        canvas_draw_disc(c, x + 17, y + 24, 1);
    } else {
        for(int i = 0; i < 4; ++i)
            canvas_draw_line(c, x + 10 + i * 3, y + 7, x + 12 + i * 3, y + 9);
        canvas_draw_line(c, x + 10, y + 23, x + 23, y + 28);
        canvas_draw_line(c, x + 11, y + 28, x + 24, y + 23);
    }
    for(int eye = 0; eye < 2; eye++) {
        int a = x + 12 + 10 * eye;
        if(blink || (happy && !eye && lucia)) {
            canvas_draw_line(c, a - 2, y + 14, a, y + (asleep ? 15 : 12));
            canvas_draw_line(c, a, y + (asleep ? 15 : 12), a + 2, y + 14);
        } else if(!lucia) {
            canvas_draw_rbox(c, a - 4, y + 11, 9, 5, 2);
            canvas_draw_line(c, x + 16, y + 12, x + 18, y + 12);
            canvas_set_color(c, ColorWhite);
            canvas_draw_line(c, a - 2, y + 13, a - 1, y + 12);
            canvas_set_color(c, ColorBlack);
        } else {
            canvas_draw_box(c, a - 1, y + 12, 3, 3);
            canvas_draw_dot(c, a + (eye ? 2 : -2), y + 11);
        }
        if(lucia && happy) {
            canvas_draw_dot(c, a - 1, y + 16);
            canvas_draw_dot(c, a + 1, y + 16);
        }
    }
    canvas_draw_line(c, x + 15, y + 17, x + 17, y + (sad ? 16 : 18));
    canvas_draw_line(c, x + 17, y + (sad ? 16 : 18), x + 19, y + 17);
    if(happy)
        heart(c, x + 27, y);
    else if(asleep)
        canvas_draw_str(c, x + 29, y + 7, "z");
    else if(sad)
        canvas_draw_str(c, x + 31, y + 9, "!");
}

static void envelope(Canvas* c, int x, int y) {
    canvas_draw_frame(c, x, y, 12, 8);
    canvas_draw_line(c, x + 1, y + 1, x + 5, y + 4);
    canvas_draw_line(c, x + 6, y + 4, x + 10, y + 1);
}
static void star(Canvas* c, int x, int y, int r) {
    canvas_draw_line(c, x - r, y, x + r, y);
    canvas_draw_line(c, x, y - r, x, y + r);
    if(r >= 3) canvas_draw_box(c, x - 1, y - 1, 3, 3);
}
// Each relationship tier adds a visible flourish to the two original portraits.
static void flourish(Canvas* c, unsigned tier, unsigned grudge, bool asleep, uint32_t t) {
    if(asleep) return;
    unsigned beat = (t / 230) % 6;
    if(grudge) {
        if(grudge == 2) {
            canvas_draw_line(c, 30, 16, 34, 19);
            canvas_draw_line(c, 30, 19, 34, 16);
            canvas_draw_line(c, 32, 14, 32, 21);
        } else {
            canvas_draw_dot(c, 33, 20 + beat);
            canvas_draw_box(c, 32, 21 + beat, 3, 2);
        }
        return;
    }
    if(tier == 0) {
        canvas_draw_dot(c, 36, 22 + beat);
        return;
    }
    if(tier == 1) {
        star(c, 36, 22, 1 + (beat % 2));
        return;
    }
    star(c, 5, 20, 1 + (beat % 3));
    if(tier >= 3) heart(c, 30, 24 - beat);
    if(tier >= 4) heart(c, 1, 39 - beat);
    if(tier >= 5) {
        star(c, 13 + beat * 2, 15, 2);
        star(c, 34, 41, 1 + (beat % 3));
    }
}
