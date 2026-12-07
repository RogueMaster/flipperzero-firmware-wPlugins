#include "vbe_value_view.h"

#include <furi.h>
#include <gui/canvas.h>
#include <gui/elements.h>
#include <input/input.h>
#include <stdio.h>
#include <string.h>

#define TOAST_MS 1400

struct VbeValueView {
    View* view;
    FuriTimer* toast_timer;
    VbeValueViewCallback callback;
    void* callback_context;
};

typedef struct {
    char header[28];
    char tag[12];
    char number[24];
    char was[28];
    char toast[32];
    bool has_number;
    bool toast_on;
    bool grid;
    uint8_t bytes[16];
    uint8_t hl_off;
    uint8_t hl_len;
    uint32_t step;
} VbeValueModel;

static void vbe_value_view_draw(Canvas* canvas, void* _model) {
    VbeValueModel* m = _model;

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    // Header
    canvas_set_font(canvas, FontPrimary);
    char head[28];
    snprintf(head, sizeof(head), "%s", m->header);
    canvas_draw_str(canvas, 2, 9, head);
    canvas_set_font(canvas, FontSecondary);
    if(m->tag[0]) canvas_draw_str_aligned(canvas, 126, 9, AlignRight, AlignBottom, m->tag);
    canvas_draw_line(canvas, 0, 11, 127, 11);

    if(!m->has_number) {
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 28, AlignCenter, AlignBottom, "Not a value block now");
        canvas_draw_str_aligned(canvas, 64, 38, AlignCenter, AlignBottom, "(changed in Advanced)");
        elements_button_left(canvas, "Back");
    } else {
        // Number: sign in FontPrimary, digits in FontBigNumbers; falls back to a small font.
        const bool neg = m->number[0] == '-';
        const char* digits = neg ? m->number + 1 : m->number;
        canvas_set_font(canvas, FontBigNumbers);
        uint16_t w = canvas_string_width(canvas, digits);
        if(neg) w += 8;
        if(w <= 126) {
            int x = 64 - w / 2;
            if(neg) {
                canvas_set_font(canvas, FontPrimary);
                canvas_draw_str(canvas, x, m->grid ? 26 : 28, "-");
                x += 8;
                canvas_set_font(canvas, FontBigNumbers);
            }
            canvas_draw_str(canvas, x, m->grid ? 28 : 30, digits);
        } else {
            canvas_set_font(canvas, FontSecondary);
            canvas_draw_str_aligned(
                canvas, 64, m->grid ? 26 : 28, AlignCenter, AlignBottom, m->number);
        }

        canvas_set_font(canvas, FontSecondary);
        if(m->grid) {
            for(uint8_t r = 0; r < 2; r++) {
                for(uint8_t k = 0; k < 8; k++) {
                    const uint8_t j = r * 8 + k;
                    const int x = 16 + k * 12;
                    const int base = 39 + r * 10;
                    const bool on = j >= m->hl_off && j < m->hl_off + m->hl_len;
                    char hx[3];
                    snprintf(hx, sizeof(hx), "%02X", m->bytes[j]);
                    if(on) {
                        canvas_set_color(canvas, ColorBlack);
                        canvas_draw_box(canvas, x - 1, base - 8, 12, 9);
                        canvas_set_color(canvas, ColorWhite);
                    } else {
                        canvas_set_color(canvas, ColorBlack);
                    }
                    canvas_draw_str(canvas, x, base, hx);
                }
            }
            canvas_set_color(canvas, ColorBlack);
        } else {
            if(m->was[0]) {
                canvas_draw_str_aligned(canvas, 64, 39, AlignCenter, AlignBottom, m->was);
            }
            char line[40];
            snprintf(line, sizeof(line), "step %lu  ^v change", (unsigned long)m->step);
            canvas_draw_str_aligned(canvas, 64, 49, AlignCenter, AlignBottom, line);
        }

        char b[16];
        snprintf(b, sizeof(b), "-%lu", (unsigned long)m->step);
        elements_button_left(canvas, b);
        elements_button_center(canvas, "Menu");
        snprintf(b, sizeof(b), "+%lu", (unsigned long)m->step);
        elements_button_right(canvas, b);
    }

    if(m->toast_on) {
        canvas_set_font(canvas, FontSecondary);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_box(canvas, 5, 21, 118, 22);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_rframe(canvas, 6, 22, 116, 20, 2);
        canvas_draw_str_aligned(canvas, 64, 36, AlignCenter, AlignBottom, m->toast);
    }
}

static void toast_timer_callback(void* context) {
    VbeValueView* v = context;
    with_view_model(v->view, VbeValueModel * m, { m->toast_on = false; }, true);
}

static bool vbe_value_view_input(InputEvent* event, void* context) {
    VbeValueView* v = context;

    if(event->key == InputKeyBack) return false;

    const bool is_ok = event->key == InputKeyOk;
    if(is_ok ? event->type != InputTypeShort :
               (event->type != InputTypeShort && event->type != InputTypeRepeat)) {
        return true;
    }

    bool has_number = false;
    with_view_model(
        v->view,
        VbeValueModel * m,
        {
            m->toast_on = false;
            has_number = m->has_number;
        },
        true);

    if(has_number && v->callback) {
        VbeValueKey key = VbeValueKeyOk;
        switch(event->key) {
        case InputKeyLeft:
            key = VbeValueKeyLeft;
            break;
        case InputKeyRight:
            key = VbeValueKeyRight;
            break;
        case InputKeyUp:
            key = VbeValueKeyUp;
            break;
        case InputKeyDown:
            key = VbeValueKeyDown;
            break;
        default:
            break;
        }
        v->callback(v->callback_context, key);
    }
    return true;
}

VbeValueView* vbe_value_view_alloc(void) {
    VbeValueView* v = malloc(sizeof(VbeValueView));
    v->callback = NULL;
    v->callback_context = NULL;
    v->view = view_alloc();
    view_set_context(v->view, v);
    view_allocate_model(v->view, ViewModelTypeLocking, sizeof(VbeValueModel));
    view_set_draw_callback(v->view, vbe_value_view_draw);
    view_set_input_callback(v->view, vbe_value_view_input);
    v->toast_timer = furi_timer_alloc(toast_timer_callback, FuriTimerTypeOnce, v);
    return v;
}

void vbe_value_view_free(VbeValueView* v) {
    furi_assert(v);
    furi_timer_stop(v->toast_timer);
    furi_timer_free(v->toast_timer);
    view_free(v->view);
    free(v);
}

View* vbe_value_view_get_view(VbeValueView* v) {
    furi_assert(v);
    return v->view;
}

void vbe_value_view_set_callback(VbeValueView* v, VbeValueViewCallback callback, void* context) {
    furi_assert(v);
    v->callback = callback;
    v->callback_context = context;
}

void vbe_value_view_set(
    VbeValueView* v,
    const char* header,
    const char* tag,
    const char* number,
    const char* was,
    uint32_t step) {
    furi_assert(v);
    with_view_model(
        v->view,
        VbeValueModel * m,
        {
            snprintf(m->header, sizeof(m->header), "%s", header);
            snprintf(m->tag, sizeof(m->tag), "%s", tag ? tag : "");
            m->has_number = number != NULL;
            snprintf(m->number, sizeof(m->number), "%s", number ? number : "");
            snprintf(m->was, sizeof(m->was), "%s", was ? was : "");
            m->step = step;
        },
        true);
}

void vbe_value_view_show_toast(VbeValueView* v, const char* text) {
    furi_assert(v);
    with_view_model(
        v->view,
        VbeValueModel * m,
        {
            snprintf(m->toast, sizeof(m->toast), "%s", text);
            m->toast_on = true;
        },
        true);
    furi_timer_start(v->toast_timer, furi_ms_to_ticks(TOAST_MS));
}

void vbe_value_view_set_grid(
    VbeValueView* v,
    const uint8_t* bytes16,
    uint8_t hl_offset,
    uint8_t hl_length) {
    furi_assert(v);
    with_view_model(
        v->view,
        VbeValueModel * m,
        {
            m->grid = bytes16 != NULL;
            if(bytes16) memcpy(m->bytes, bytes16, 16);
            m->hl_off = hl_offset;
            m->hl_len = hl_length;
        },
        true);
}
