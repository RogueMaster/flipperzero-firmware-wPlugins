// SPDX-License-Identifier: GPL-3.0-only
#include "mt_view_keyer.h"
#include "mt_morse.h"
#include "mt_view_header.h"

#include <furi_hal_speaker.h>
#include <gui/elements.h>

#define MT_KEYER_TICK_MS     20 // how often the gaps are looked at
#define MT_KEYER_TONE_HZ     700.0f
#define MT_KEYER_TONE_VOLUME 0.6f
#define MT_KEYER_MIN_WPM     5
#define MT_KEYER_MAX_WPM     30
#define MT_KEYER_TEXT_LEN    200

struct MtViewKeyer {
    View* view;
    MtModel* model;
    FuriTimer* timer;
    MtViewKeyerSendCallback send_cb;
    void* send_ctx;
    MtViewKeyerSpeedCallback speed_cb;
    void* speed_ctx;
    bool tone; // GUI thread only: the speaker is ours and sounding
};

typedef struct {
    uint32_t to;
    uint8_t channel;
    uint8_t wpm;
    MtMorseKeyer keyer;
    uint32_t edge_tick; // when the key last went down or up
    char text[MT_KEYER_TEXT_LEN + 1];
    uint8_t len;
} MtViewKeyerModel;

static void mt_view_keyer_draw(Canvas* canvas, void* _model) {
    MtViewKeyerModel* vm = _model;
    char line[40];

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    snprintf(line, sizeof(line), "%u wpm", vm->wpm);
    mt_view_header_draw(canvas, "Morse", line);

    // What is keyed, its last two lines, with a cursor where the next character goes.
    canvas_set_font(canvas, FontSecondary);
    const char* tail = vm->text;
    size_t len = vm->len;
    // From the end back, as much as fits two lines of 126 pixels.
    size_t start = len;
    uint16_t width = 0;
    uint8_t lines = 1;
    while(start > 0) {
        uint16_t w = canvas_glyph_width(canvas, (uint8_t)tail[start - 1]);
        if(width + w > 120) {
            if(lines == 2) break;
            lines++;
            width = 0;
        }
        width += w;
        start--;
    }
    // Lay it out forward from there.
    int32_t x = 0;
    int32_t y = 25;
    for(size_t i = start; i < len; i++) {
        uint16_t w = canvas_glyph_width(canvas, (uint8_t)tail[i]);
        if(x + w > 120) {
            x = 0;
            y += 10;
        }
        char c[2] = {tail[i] == ' ' ? '_' : tail[i], '\0'}; // a space is seen
        canvas_draw_str(canvas, x, y, c);
        x += w;
    }
    if((furi_get_tick() / furi_ms_to_ticks(400)) & 1) canvas_draw_box(canvas, x, y - 7, 2, 8);

    // The character being keyed, big.
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 48, AlignCenter, AlignBottom, vm->keyer.symbols);
    canvas_set_font(canvas, FontSecondary);
    if(vm->keyer.down) canvas_draw_disc(canvas, 6, 44, 3);
    elements_button_left(canvas, "Del");
    if(vm->len) elements_button_right(canvas, "Send");
}

static void mt_view_keyer_tone(MtViewKeyer* v, bool on) {
    if(on && !v->tone) {
        if(furi_hal_speaker_acquire(30)) {
            furi_hal_speaker_start(MT_KEYER_TONE_HZ, MT_KEYER_TONE_VOLUME);
            v->tone = true;
        }
    } else if(!on && v->tone) {
        furi_hal_speaker_stop();
        furi_hal_speaker_release();
        v->tone = false;
    }
}

// Timer thread: the gaps finish characters and words.
static void mt_view_keyer_tick(void* context) {
    MtViewKeyer* v = context;
    with_view_model(
        v->view,
        MtViewKeyerModel * vm,
        {
            uint32_t idle =
                (furi_get_tick() - vm->edge_tick) * 1000 / furi_kernel_get_tick_frequency();
            char c = mt_morse_key_idle(&vm->keyer, idle);
            // A word gap with nothing before it, or after a space already, adds nothing.
            if(c && !(c == ' ' && (!vm->len || vm->text[vm->len - 1] == ' ')) &&
               vm->len < MT_KEYER_TEXT_LEN) {
                vm->text[vm->len++] = c;
                vm->text[vm->len] = '\0';
            }
        },
        true);
}

static bool mt_view_keyer_input(InputEvent* event, void* context) {
    MtViewKeyer* v = context;
    if(event->key == InputKeyOk) {
        if(event->type == InputTypePress || event->type == InputTypeRelease) {
            bool down = event->type == InputTypePress;
            mt_view_keyer_tone(v, down);
            with_view_model(
                v->view,
                MtViewKeyerModel * vm,
                {
                    uint32_t now = furi_get_tick();
                    if(down) {
                        mt_morse_key_down(&vm->keyer);
                    } else {
                        uint32_t held =
                            (now - vm->edge_tick) * 1000 / furi_kernel_get_tick_frequency();
                        mt_morse_key_up(&vm->keyer, held);
                    }
                    vm->edge_tick = now;
                },
                true);
        }
        return true; // OK's short and long presses are keying too
    }
    bool step = event->type == InputTypeShort || event->type == InputTypeRepeat;
    if(step && event->key == InputKeyLeft) {
        // The character being keyed, or else the last one keyed.
        with_view_model(
            v->view,
            MtViewKeyerModel * vm,
            {
                if(vm->keyer.count) {
                    vm->keyer.count = 0;
                    vm->keyer.symbols[0] = '\0';
                    vm->keyer.letter_open = false;
                } else if(vm->len) {
                    vm->text[--vm->len] = '\0';
                }
                vm->keyer.word_open = false; // no space comes of the pause that follows
            },
            true);
        return true;
    }
    if(step && (event->key == InputKeyUp || event->key == InputKeyDown)) {
        uint8_t wpm = 0;
        with_view_model(
            v->view,
            MtViewKeyerModel * vm,
            {
                if(event->key == InputKeyUp && vm->wpm < MT_KEYER_MAX_WPM) vm->wpm++;
                if(event->key == InputKeyDown && vm->wpm > MT_KEYER_MIN_WPM) vm->wpm--;
                // A new speed is a fresh start for the estimate; the text stays.
                char symbols[MT_MORSE_MAX_SYMBOLS + 1];
                strlcpy(symbols, vm->keyer.symbols, sizeof(symbols));
                mt_morse_keyer_init(&vm->keyer, vm->wpm);
                wpm = vm->wpm;
            },
            true);
        if(v->speed_cb) v->speed_cb(v->speed_ctx, wpm);
        return true;
    }
    if(event->type == InputTypeShort && event->key == InputKeyRight) {
        char* text = malloc(MT_KEYER_TEXT_LEN + 1);
        uint32_t to = 0;
        uint8_t channel = 0;
        with_view_model(
            v->view,
            MtViewKeyerModel * vm,
            {
                // The trailing space a word gap left is not sent.
                size_t len = vm->len;
                while(len && vm->text[len - 1] == ' ')
                    len--;
                memcpy(text, vm->text, len);
                text[len] = '\0';
                to = vm->to;
                channel = vm->channel;
            },
            false);
        if(text[0] && v->send_cb) v->send_cb(v->send_ctx, to, channel, text);
        free(text);
        return true;
    }
    return false;
}

static void mt_view_keyer_enter(void* context) {
    MtViewKeyer* v = context;
    furi_timer_start(v->timer, furi_ms_to_ticks(MT_KEYER_TICK_MS));
}

static void mt_view_keyer_exit(void* context) {
    MtViewKeyer* v = context;
    furi_timer_stop(v->timer);
    mt_view_keyer_tone(v, false); // left with the key held down
    with_view_model(v->view, MtViewKeyerModel * vm, { vm->keyer.down = false; }, false);
}

MtViewKeyer* mt_view_keyer_alloc(MtModel* model) {
    MtViewKeyer* v = malloc(sizeof(MtViewKeyer));
    memset(v, 0, sizeof(MtViewKeyer));
    v->model = model;
    v->view = view_alloc();
    view_allocate_model(v->view, ViewModelTypeLocking, sizeof(MtViewKeyerModel));
    with_view_model(
        v->view,
        MtViewKeyerModel * vm,
        {
            memset(vm, 0, sizeof(MtViewKeyerModel));
            vm->wpm = 12;
            mt_morse_keyer_init(&vm->keyer, vm->wpm);
        },
        false);
    v->timer = furi_timer_alloc(mt_view_keyer_tick, FuriTimerTypePeriodic, v);
    view_set_context(v->view, v);
    view_set_draw_callback(v->view, mt_view_keyer_draw);
    view_set_input_callback(v->view, mt_view_keyer_input);
    view_set_enter_callback(v->view, mt_view_keyer_enter);
    view_set_exit_callback(v->view, mt_view_keyer_exit);
    return v;
}

void mt_view_keyer_free(MtViewKeyer* v) {
    furi_check(v);
    furi_timer_stop(v->timer);
    furi_timer_free(v->timer);
    mt_view_keyer_tone(v, false);
    view_free(v->view);
    free(v);
}

View* mt_view_keyer_get_view(MtViewKeyer* v) {
    return v->view;
}

void mt_view_keyer_set_send_callback(
    MtViewKeyer* v,
    MtViewKeyerSendCallback callback,
    void* context) {
    v->send_cb = callback;
    v->send_ctx = context;
}

void mt_view_keyer_set_speed_callback(
    MtViewKeyer* v,
    MtViewKeyerSpeedCallback callback,
    void* context) {
    v->speed_cb = callback;
    v->speed_ctx = context;
}

void mt_view_keyer_set_target(MtViewKeyer* v, uint32_t to, uint8_t channel, uint8_t wpm) {
    with_view_model(
        v->view,
        MtViewKeyerModel * vm,
        {
            vm->to = to;
            vm->channel = channel;
            vm->wpm = wpm < MT_KEYER_MIN_WPM ? 12 :
                      wpm > MT_KEYER_MAX_WPM ? MT_KEYER_MAX_WPM :
                                               wpm;
            mt_morse_keyer_init(&vm->keyer, vm->wpm);
            vm->len = 0;
            vm->text[0] = '\0';
            vm->edge_tick = furi_get_tick();
        },
        true);
}
