#include "vbe_list.h"

#include <furi.h>
#include <gui/canvas.h>
#include <gui/elements.h>
#include <input/input.h>
#include <stdio.h>
#include <string.h>

#define ROW_H       10
#define ROW_Y0      12
#define RIGHT_MAX_W 76
#define TOAST_MS    1400

struct VbeList {
    View* view;
    FuriTimer* toast_timer;
    VbeListCallback callback;
    void* callback_context;
};

typedef struct {
    char left[28];
    char right[16];
    uint32_t id;
} VbeListItem;

typedef struct {
    char title[28];
    VbeListItem items[VBE_LIST_MAX_ITEMS];
    uint8_t count;
    uint8_t selected;
    uint8_t top;
    char footer_left[10];
    char footer_right[10];
    bool footer;
    uint8_t visible;
    char toast[48];
    bool toast_on;
} VbeListModel;

/** Draws text cut with a trailing '.' so it fits in max_w pixels. */
static void draw_fit(Canvas* canvas, int x, int y, Align h, const char* text, uint16_t max_w) {
    char buf[40];
    snprintf(buf, sizeof(buf), "%s", text);
    if(canvas_string_width(canvas, buf) > max_w) {
        size_t n = strlen(buf);
        while(n > 1) {
            buf[n - 1] = '.';
            buf[n] = '\0';
            if(canvas_string_width(canvas, buf) <= max_w) break;
            buf[n - 1] = '\0';
            n--;
        }
    }
    canvas_draw_str_aligned(canvas, x, y, h, AlignBottom, buf);
}

static void vbe_list_draw(Canvas* canvas, void* _model) {
    VbeListModel* m = _model;

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    canvas_set_font(canvas, FontPrimary);
    draw_fit(canvas, 2, 9, AlignLeft, m->title, 124);
    canvas_draw_line(canvas, 0, 11, 127, 11);

    canvas_set_font(canvas, FontSecondary);
    const bool scroll = m->count > m->visible;
    const uint8_t row_w = scroll ? 124 : 128;

    for(uint8_t k = 0; k < m->visible && m->top + k < m->count; k++) {
        const VbeListItem* it = &m->items[m->top + k];
        const int y = ROW_Y0 + k * ROW_H;
        const bool on = (m->top + k) == m->selected;

        canvas_set_color(canvas, ColorBlack);
        if(on) canvas_draw_box(canvas, 0, y, row_w, ROW_H);
        canvas_set_color(canvas, on ? ColorWhite : ColorBlack);

        uint16_t right_w = 0;
        if(it->right[0]) {
            right_w = canvas_string_width(canvas, it->right);
            if(right_w > RIGHT_MAX_W) right_w = RIGHT_MAX_W;
            draw_fit(canvas, row_w - 3, y + 8, AlignRight, it->right, RIGHT_MAX_W);
            right_w += 4;
        }
        draw_fit(canvas, 3, y + 8, AlignLeft, it->left, row_w - 6 - right_w);
    }
    canvas_set_color(canvas, ColorBlack);

    if(scroll) {
        const int track = m->visible * ROW_H + 1;
        for(int y = ROW_Y0 - 1; y < ROW_Y0 - 1 + track; y += 2)
            canvas_draw_dot(canvas, 126, y);
        int h = (track * m->visible) / m->count;
        if(h < 4) h = 4;
        const int y = ROW_Y0 - 1 + ((track - h) * m->selected) / (m->count - 1);
        canvas_draw_box(canvas, 125, y, 3, h);
    }

    if(m->footer) {
        if(m->footer_left[0]) elements_button_left(canvas, m->footer_left);
        if(m->footer_right[0]) elements_button_right(canvas, m->footer_right);
    }

    if(m->toast_on) {
        // Greedy word wrap in 108 px, at most 3 lines.
        char lines[3][48] = {{0}};
        uint8_t n = 0;
        const char* p = m->toast;
        while(*p && n < 3) {
            char* line = lines[n];
            size_t len = 0;
            while(*p) {
                const char* sp = strchr(p, ' ');
                size_t wlen = sp ? (size_t)(sp - p) : strlen(p);
                if(len + 1 + wlen >= sizeof(lines[0])) break;
                char saved[48];
                memcpy(saved, line, sizeof(saved));
                if(len) line[len++] = ' ';
                memcpy(line + len, p, wlen);
                line[len + wlen] = '\0';
                if(len && canvas_string_width(canvas, line) > 108) {
                    memcpy(line, saved, sizeof(saved));
                    break;
                }
                len = strlen(line);
                p += wlen;
                if(*p == ' ') p++;
            }
            if(len == 0) break; // a word that does not fit in a line: give up
            n++;
        }
        const int h = n * 10 + 6;
        const int y = 32 - h / 2;
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_box(canvas, 5, y - 1, 118, h + 2);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_rframe(canvas, 6, y, 116, h, 2);
        for(uint8_t i = 0; i < n; i++) {
            canvas_draw_str_aligned(
                canvas, 64, y + 3 + (i + 1) * 10 - 2, AlignCenter, AlignBottom, lines[i]);
        }
    }
}

static void toast_timer_callback(void* context) {
    VbeList* list = context;
    with_view_model(list->view, VbeListModel * m, { m->toast_on = false; }, true);
}

static bool vbe_list_input(InputEvent* event, void* context) {
    VbeList* list = context;

    if(event->key == InputKeyBack) return false;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return true;

    bool activate = false;
    uint32_t id = 0;

    with_view_model(
        list->view,
        VbeListModel * m,
        {
            m->toast_on = false;
            if(m->count > 0) {
                if(event->key == InputKeyUp) {
                    m->selected = (m->selected + m->count - 1) % m->count;
                } else if(event->key == InputKeyDown) {
                    m->selected = (m->selected + 1) % m->count;
                } else if(event->key == InputKeyOk && event->type == InputTypeShort) {
                    activate = true;
                    id = m->items[m->selected].id;
                } else if(m->footer && event->type == InputTypeShort) {
                    if(event->key == InputKeyLeft && m->footer_left[0]) {
                        activate = true;
                        id = VBE_LIST_ID_FOOTER_LEFT;
                    } else if(event->key == InputKeyRight && m->footer_right[0]) {
                        activate = true;
                        id = VBE_LIST_ID_FOOTER_RIGHT;
                    }
                }
                if(m->selected < m->top) m->top = m->selected;
                if(m->selected >= m->top + m->visible) m->top = m->selected - m->visible + 1;
            }
        },
        true);

    if(activate && list->callback) list->callback(list->callback_context, id);
    return true;
}

VbeList* vbe_list_alloc(void) {
    VbeList* list = malloc(sizeof(VbeList));
    list->callback = NULL;
    list->callback_context = NULL;
    list->view = view_alloc();
    view_set_context(list->view, list);
    view_allocate_model(list->view, ViewModelTypeLocking, sizeof(VbeListModel));
    view_set_draw_callback(list->view, vbe_list_draw);
    view_set_input_callback(list->view, vbe_list_input);
    list->toast_timer = furi_timer_alloc(toast_timer_callback, FuriTimerTypeOnce, list);
    return list;
}

void vbe_list_free(VbeList* list) {
    furi_assert(list);
    furi_timer_stop(list->toast_timer);
    furi_timer_free(list->toast_timer);
    view_free(list->view);
    free(list);
}

View* vbe_list_get_view(VbeList* list) {
    furi_assert(list);
    return list->view;
}

void vbe_list_set_callback(VbeList* list, VbeListCallback callback, void* context) {
    furi_assert(list);
    list->callback = callback;
    list->callback_context = context;
}

void vbe_list_reset(VbeList* list, const char* title) {
    furi_assert(list);
    furi_timer_stop(list->toast_timer);
    with_view_model(
        list->view,
        VbeListModel * m,
        {
            memset(m, 0, sizeof(VbeListModel));
            snprintf(m->title, sizeof(m->title), "%s", title);
            m->visible = 5;
        },
        true);
}

void vbe_list_add(VbeList* list, const char* left, const char* right, uint32_t id) {
    furi_assert(list);
    with_view_model(
        list->view,
        VbeListModel * m,
        {
            if(m->count < VBE_LIST_MAX_ITEMS) {
                VbeListItem* it = &m->items[m->count++];
                snprintf(it->left, sizeof(it->left), "%s", left);
                snprintf(it->right, sizeof(it->right), "%s", right ? right : "");
                it->id = id;
            }
        },
        true);
}

void vbe_list_set_selected(VbeList* list, uint32_t index) {
    furi_assert(list);
    with_view_model(
        list->view,
        VbeListModel * m,
        {
            if(m->count == 0) {
                m->selected = 0;
                m->top = 0;
            } else {
                m->selected = index >= m->count ? m->count - 1 : (uint8_t)index;
                if(m->selected < m->top) m->top = m->selected;
                if(m->selected >= m->top + m->visible) m->top = m->selected - m->visible + 1;
            }
        },
        true);
}

uint32_t vbe_list_get_selected(VbeList* list) {
    furi_assert(list);
    uint32_t sel = 0;
    with_view_model(list->view, VbeListModel * m, { sel = m->selected; }, false);
    return sel;
}

void vbe_list_show_toast(VbeList* list, const char* text) {
    furi_assert(list);
    with_view_model(
        list->view,
        VbeListModel * m,
        {
            snprintf(m->toast, sizeof(m->toast), "%s", text);
            m->toast_on = true;
        },
        true);
    furi_timer_start(list->toast_timer, furi_ms_to_ticks(TOAST_MS));
}

void vbe_list_set_footer(VbeList* list, const char* left, const char* right) {
    furi_assert(list);
    with_view_model(
        list->view,
        VbeListModel * m,
        {
            m->footer = true;
            m->visible = 4;
            snprintf(m->footer_left, sizeof(m->footer_left), "%s", left ? left : "");
            snprintf(m->footer_right, sizeof(m->footer_right), "%s", right ? right : "");
        },
        true);
}
