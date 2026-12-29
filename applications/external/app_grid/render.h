#pragma once

#include <stddef.h>
#include "grid_internal.h"

/* Common drawing operations for themes. grid_draw() owns frame setup and
 * reports whether a selected name needs another frame for scrolling. */
#define TOP_BAR 14

void draw_icon(Canvas* c, const uint8_t* icon, int x, int y, int scale, bool white);
bool lit(const uint8_t* icon, int row, int col);
void draw_haloed(Canvas* c, const uint8_t* icon, int x, int y, int scale);
bool mark_under(const Grid* g, Canvas* c, int x, int y, int w, int h, int r);
void mark_over(const Grid* g, Canvas* c, int x, int y, int w, int h, int r);
int lift(const Grid* g, bool on, int scale);
void draw_cell(const Grid* g, Canvas* c, uint16_t cell, int x, int y, int scale);
void dots_across(Canvas* c, int x, int to, int y);
void dots_down(Canvas* c, int x, int y, int to);
void fit_name(Canvas* c, const char* name, char* out, size_t size, int width);
bool name_part(const Grid* g, Canvas* c, const char* name, bool on, int width, char* out);
void draw_name(
    const Grid* g,
    Canvas* c,
    const char* name,
    bool on,
    int x,
    int y,
    int width,
    Align align);
void draw_top_bar(const Grid* g, Canvas* c);
void draw_scroll(Canvas* c, int y, int track, int at, int shown, int total);
void position(const Grid* g, char* text, size_t size);
void draw_heading(const Grid* g, Canvas* c);
