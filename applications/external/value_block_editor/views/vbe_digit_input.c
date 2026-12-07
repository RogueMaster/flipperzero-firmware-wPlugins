#include "vbe_digit_input.h"

#include <furi.h>
#include <gui/canvas.h>
#include <input/input.h>
#include <stdio.h>
#include <string.h>

#define DIGITS_MAX 20 // u64 max is 20 digits
#define TOAST_MS   1400

struct VbeDigitInput {
    View* view;
    FuriTimer* toast_timer;
    VbeDigitInputCallback callback;
    void* callback_context;
};

typedef struct {
    char title[24];
    char range[48];
    char range2[32]; // second range line, only for wide signed numbers
    char toast_line1[24];
    char toast_line2[24];
    bool toast_on;
    uint8_t digits[DIGITS_MAX];
    uint8_t digit_count;
    bool allow_negative;
    bool negative;
    uint8_t cursor; // cell index; with allow_negative cell 0 is the sign
    uint64_t min_pos;
    uint64_t max_pos;
    uint64_t max_neg;
} VbeDigitInputModel;

static void u64_to_str(uint64_t value, char* out, size_t out_size) {
    char tmp[DIGITS_MAX + 1];
    size_t n = 0;
    do {
        tmp[n++] = (char)('0' + (value % 10));
        value /= 10;
    } while(value > 0 && n < sizeof(tmp));

    size_t i = 0;
    while(n > 0 && i + 1 < out_size) {
        out[i++] = tmp[--n];
    }
    out[i] = '\0';
}

static uint8_t count_digits(uint64_t value) {
    uint8_t n = 1;
    while(value >= 10) {
        value /= 10;
        n++;
    }
    return n;
}

static void vbe_digit_input_draw(Canvas* canvas, void* _model) {
    VbeDigitInputModel* m = _model;

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    // Header
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 9, m->title);
    canvas_draw_line(canvas, 0, 11, 127, 11);

    // Digit cells
    const uint8_t cells = m->digit_count + (m->allow_negative ? 1 : 0);
    const bool big = cells <= 10;
    const uint8_t adv = big ? 12 : 6;
    const uint8_t baseline = big ? 30 : 28;
    const int x0 = 64 - (cells * adv) / 2;

    for(uint8_t i = 0; i < cells; i++) {
        const int cx = x0 + i * adv + adv / 2;
        char text[2] = {0, 0};
        const bool is_sign = m->allow_negative && i == 0;
        if(is_sign) {
            text[0] = m->negative ? '-' : '+';
            canvas_set_font(canvas, FontPrimary);
        } else {
            text[0] = (char)('0' + m->digits[i - (m->allow_negative ? 1 : 0)]);
            canvas_set_font(canvas, big ? FontBigNumbers : FontSecondary);
        }
        canvas_draw_str_aligned(canvas, cx, baseline, AlignCenter, AlignBottom, text);
    }
    canvas_draw_box(canvas, x0 + m->cursor * adv + 1, baseline + 3, adv - 2, 2);

    // Range and key hints
    canvas_set_font(canvas, FontSecondary);
    if(m->range2[0]) {
        canvas_draw_str_aligned(canvas, 64, 42, AlignCenter, AlignBottom, m->range);
        canvas_draw_str_aligned(canvas, 64, 51, AlignCenter, AlignBottom, m->range2);
        canvas_draw_str_aligned(canvas, 64, 61, AlignCenter, AlignBottom, "^v <> edit  OK save");
    } else {
        canvas_draw_str_aligned(canvas, 64, 43, AlignCenter, AlignBottom, m->range);
        canvas_draw_str_aligned(canvas, 64, 52, AlignCenter, AlignBottom, "^v digit  <> move");
        canvas_draw_str_aligned(canvas, 64, 61, AlignCenter, AlignBottom, "OK save  Back cancel");
    }

    // Toast
    if(m->toast_on) {
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_box(canvas, 3, 16, 122, 32);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_rframe(canvas, 4, 17, 120, 30, 2);
        canvas_draw_str_aligned(canvas, 64, 30, AlignCenter, AlignBottom, m->toast_line1);
        canvas_draw_str_aligned(canvas, 64, 42, AlignCenter, AlignBottom, m->toast_line2);
    }
}

static void toast_set(VbeDigitInputModel* m, const char* line1, const char* line2) {
    snprintf(m->toast_line1, sizeof(m->toast_line1), "%s", line1);
    snprintf(m->toast_line2, sizeof(m->toast_line2), "%s", line2);
    m->toast_on = true;
}

static void toast_timer_callback(void* context) {
    VbeDigitInput* digit_input = context;
    with_view_model(
        digit_input->view, VbeDigitInputModel * m, { m->toast_on = false; }, true);
}

static bool vbe_digit_input_input(InputEvent* event, void* context) {
    VbeDigitInput* digit_input = context;

    if(event->key == InputKeyBack) {
        return false; // the scene manager pops the scene: cancel
    }

    const bool is_press = event->type == InputTypeShort;
    const bool is_move = is_press || event->type == InputTypeRepeat;
    if(!is_move) return true;

    bool done = false;
    bool negative = false;
    uint64_t magnitude = 0;
    bool toast_started = false;

    with_view_model(
        digit_input->view,
        VbeDigitInputModel * m,
        {
            m->toast_on = false;
            const uint8_t cells = m->digit_count + (m->allow_negative ? 1 : 0);

            if(event->key == InputKeyLeft) {
                m->cursor = (m->cursor + cells - 1) % cells;
            } else if(event->key == InputKeyRight) {
                m->cursor = (m->cursor + 1) % cells;
            } else if(event->key == InputKeyUp || event->key == InputKeyDown) {
                if(m->allow_negative && m->cursor == 0) {
                    m->negative = !m->negative;
                } else {
                    uint8_t* d = &m->digits[m->cursor - (m->allow_negative ? 1 : 0)];
                    *d = (*d + (event->key == InputKeyUp ? 1 : 9)) % 10;
                }
            } else if(event->key == InputKeyOk && is_press) {
                // Digits to magnitude, watching for u64 overflow.
                uint64_t mag = 0;
                bool overflow = false;
                for(uint8_t i = 0; i < m->digit_count; i++) {
                    if(mag > (UINT64_MAX - m->digits[i]) / 10) {
                        overflow = true;
                        break;
                    }
                    mag = mag * 10 + m->digits[i];
                }

                char num[DIGITS_MAX + 2];
                const bool neg = m->allow_negative && m->negative && mag != 0;
                if(neg) {
                    if(overflow || mag > m->max_neg) {
                        num[0] = '-';
                        u64_to_str(m->max_neg, num + 1, sizeof(num) - 1);
                        toast_set(m, "Too small. Min", num);
                        toast_started = true;
                    }
                } else if(overflow || mag > m->max_pos) {
                    u64_to_str(m->max_pos, num, sizeof(num));
                    toast_set(m, "Too big. Max", num);
                    toast_started = true;
                } else if(!m->allow_negative && mag < m->min_pos) {
                    u64_to_str(m->min_pos, num, sizeof(num));
                    toast_set(m, "Too small. Min", num);
                    toast_started = true;
                }

                if(!toast_started) {
                    done = true;
                    negative = neg;
                    magnitude = mag;
                }
            }
        },
        true);

    if(toast_started) {
        furi_timer_start(digit_input->toast_timer, furi_ms_to_ticks(TOAST_MS));
    }
    if(done && digit_input->callback) {
        digit_input->callback(digit_input->callback_context, negative, magnitude);
    }
    return true;
}

VbeDigitInput* vbe_digit_input_alloc(void) {
    VbeDigitInput* digit_input = malloc(sizeof(VbeDigitInput));
    digit_input->callback = NULL;
    digit_input->callback_context = NULL;

    digit_input->view = view_alloc();
    view_set_context(digit_input->view, digit_input);
    view_allocate_model(digit_input->view, ViewModelTypeLocking, sizeof(VbeDigitInputModel));
    view_set_draw_callback(digit_input->view, vbe_digit_input_draw);
    view_set_input_callback(digit_input->view, vbe_digit_input_input);

    digit_input->toast_timer =
        furi_timer_alloc(toast_timer_callback, FuriTimerTypeOnce, digit_input);
    return digit_input;
}

void vbe_digit_input_free(VbeDigitInput* digit_input) {
    furi_assert(digit_input);
    furi_timer_stop(digit_input->toast_timer);
    furi_timer_free(digit_input->toast_timer);
    view_free(digit_input->view);
    free(digit_input);
}

View* vbe_digit_input_get_view(VbeDigitInput* digit_input) {
    furi_assert(digit_input);
    return digit_input->view;
}

void vbe_digit_input_set_callback(
    VbeDigitInput* digit_input,
    VbeDigitInputCallback callback,
    void* context) {
    furi_assert(digit_input);
    digit_input->callback = callback;
    digit_input->callback_context = context;
}

void vbe_digit_input_setup(
    VbeDigitInput* digit_input,
    const char* title,
    bool negative,
    uint64_t magnitude,
    bool allow_negative,
    uint64_t min_pos,
    uint64_t max_pos,
    uint64_t max_neg) {
    furi_assert(digit_input);
    furi_timer_stop(digit_input->toast_timer);

    with_view_model(
        digit_input->view,
        VbeDigitInputModel * m,
        {
            memset(m, 0, sizeof(VbeDigitInputModel));
            snprintf(m->title, sizeof(m->title), "%s", title);
            m->allow_negative = allow_negative;
            m->negative = allow_negative && negative;
            m->min_pos = min_pos;
            m->max_pos = max_pos;
            m->max_neg = allow_negative ? max_neg : 0;

            const uint64_t widest = (allow_negative && max_neg > max_pos) ? max_neg : max_pos;
            m->digit_count = count_digits(widest);

            uint64_t v = magnitude;
            for(int i = m->digit_count - 1; i >= 0; i--) {
                m->digits[i] = (uint8_t)(v % 10);
                v /= 10;
            }

            // Cursor starts on the last digit (the units).
            m->cursor = m->digit_count - 1 + (allow_negative ? 1 : 0);

            char a[DIGITS_MAX + 2];
            char b[DIGITS_MAX + 2];
            u64_to_str(max_pos, b, sizeof(b));
            if(allow_negative) {
                a[0] = '-';
                u64_to_str(max_neg, a + 1, sizeof(a) - 1);
                if(m->digit_count > 8) {
                    snprintf(m->range, sizeof(m->range), "min %s", a);
                    snprintf(m->range2, sizeof(m->range2), "max %s", b);
                } else {
                    snprintf(m->range, sizeof(m->range), "%s to %s", a, b);
                }
            } else {
                snprintf(m->range, sizeof(m->range), "max %s", b);
            }
        },
        true);
}
