#pragma once
#include <stdio.h>
#include <string.h>
#include <stdint.h>
typedef struct {
    int unused;
} Gui;
typedef struct {
    int unused;
} ViewPort;
enum {
    FontSecondary = 0,
    FontPrimary = 1,
    ColorBlack = 0,
    ColorWhite = 1,
    AlignCenter = 0,
    GuiLayerFullscreen = 0
};
typedef struct {
    int font;
    unsigned lines;
    int lx1[100], ly1[100], lx2[100], ly2[100];
    unsigned count;
    char text[100][80];
    int x[100], y[100], w[100];
} Canvas;
static inline void canvas_clear(Canvas* c) {
    c->count = 0;
    c->lines = 0;
}
static inline void canvas_set_font(Canvas* c, int font) {
    c->font = font;
}
static inline unsigned canvas_string_width(Canvas* c, const char* s) {
    return (unsigned)strlen(s) * (c->font == FontPrimary ? 6u : 5u);
}
static inline void canvas_draw_str(Canvas* c, int x, int y, const char* s) {
    if(c->count < 100) {
        unsigned i = c->count++;
        snprintf(c->text[i], sizeof c->text[i], "%s", s);
        c->x[i] = x;
        c->y[i] = y;
        c->w[i] = (int)canvas_string_width(c, s);
    }
}
static inline void canvas_draw_str_aligned(Canvas* c, int x, int y, int a, int b, const char* s) {
    (void)a;
    (void)b;
    canvas_draw_str(c, x - (int)canvas_string_width(c, s) / 2, y, s);
}
#define canvas_set_color(...) ((void)0)
static inline void canvas_draw_line(Canvas* c, int x1, int y1, int x2, int y2) {
    if(c->lines < 100) {
        unsigned i = c->lines++;
        c->lx1[i] = x1;
        c->ly1[i] = y1;
        c->lx2[i] = x2;
        c->ly2[i] = y2;
    }
}
#define canvas_draw_rbox(...)             ((void)0)
#define canvas_draw_rframe(...)           ((void)0)
#define canvas_draw_box(...)              ((void)0)
#define canvas_draw_frame(...)            ((void)0)
#define view_port_alloc(...)              ((ViewPort*)0)
#define view_port_draw_callback_set(...)  ((void)0)
#define view_port_input_callback_set(...) ((void)0)
#define view_port_update(...)             ((void)0)
#define view_port_enabled_set(...)        ((void)0)
#define view_port_free(...)               ((void)0)
#define gui_add_view_port(...)            ((void)0)
#define gui_remove_view_port(...)         ((void)0)
