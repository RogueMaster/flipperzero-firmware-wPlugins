/* Copyright (c) 2026 banquii. SPDX-License-Identifier: GPL-3.0-only */
#include "ui_page.h"

#include <furi.h>
#include <gui/canvas.h>
#include <gui/elements.h>

typedef struct {
    char text[192];
    const char *left, *ok, *right;
} PageModel;

struct PageView {
    View* view;
    void (*pressed)(InputKey key, void* ctx);
    void* ctx;
};

/* The dot in a ring of the firmware's middle button, 7 x 7 */
static const uint8_t icon_ok[] = {0x1C, 0x22, 0x5D, 0x5D, 0x5D, 0x22, 0x1C};

#define SIDE_EXTRA 16 /* the firmware's side buttons are this much wider than their label */

/* Like elements_button_center, but centred between x0 and x1, and with a 1-pixel corner instead of
 * slanted sides: that leaves a gap of 3 to 4 pixels next to "More" and "Emulate". */
static void draw_ok(Canvas* c, const char* label, int32_t x0, int32_t x1) {
    const int32_t box = canvas_string_width(c, label) + 12;
    const int32_t x = x0 + (x1 - x0 - box) / 2;
    canvas_draw_box(c, x, 52, box, 12);
    canvas_draw_line(c, x - 1, 63, x - 1, 53);
    canvas_draw_line(c, x + box, 63, x + box, 53);
    canvas_set_color(c, ColorWhite);
    canvas_draw_xbm(c, x + 1, 54, 7, 7, icon_ok);
    canvas_draw_str(c, x + 11, 61, label);
    canvas_set_color(c, ColorBlack);
}

static void page_draw(Canvas* c, void* model) {
    const PageModel* m = model;
    canvas_clear(c);
    canvas_set_font(c, FontSecondary);
    if(m->text[0]) elements_multiline_text_aligned(c, 0, 0, AlignLeft, AlignTop, m->text);
    int32_t x0 = 0, x1 = 128;
    if(m->left) {
        elements_button_left(c, m->left);
        x0 = canvas_string_width(c, m->left) + SIDE_EXTRA;
    }
    if(m->right) {
        elements_button_right(c, m->right);
        x1 = 128 - (int32_t)canvas_string_width(c, m->right) - SIDE_EXTRA;
    }
    if(m->ok) draw_ok(c, m->ok, x0, x1);
}

static bool page_input(InputEvent* e, void* ctx) {
    PageView* p = ctx;
    bool shown = false;
    with_view_model(
        p->view,
        PageModel * m,
        {
            shown = (e->key == InputKeyLeft && m->left) || (e->key == InputKeyOk && m->ok) ||
                    (e->key == InputKeyRight && m->right);
        },
        false);
    if(!shown) return false;
    if(e->type == InputTypeShort) p->pressed(e->key, p->ctx);
    return true;
}

void page_view_set(
    PageView* p,
    const char* text,
    const char* left,
    const char* ok,
    const char* right) {
    with_view_model(
        p->view,
        PageModel * m,
        {
            strlcpy(m->text, text, sizeof(m->text));
            m->left = left;
            m->ok = ok;
            m->right = right;
        },
        true);
}

PageView* page_view_alloc(void (*pressed)(InputKey key, void* ctx), void* ctx) {
    PageView* p = malloc(sizeof(PageView));
    p->pressed = pressed;
    p->ctx = ctx;
    p->view = view_alloc();
    view_allocate_model(p->view, ViewModelTypeLocking, sizeof(PageModel));
    view_set_context(p->view, p);
    view_set_draw_callback(p->view, page_draw);
    view_set_input_callback(p->view, page_input);
    page_view_set(p, "", NULL, NULL, NULL);
    return p;
}

View* page_view_get_view(PageView* p) {
    return p->view;
}

void page_view_free(PageView* p) {
    view_free(p->view);
    free(p);
}
