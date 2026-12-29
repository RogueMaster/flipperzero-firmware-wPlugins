/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris */

#include "answer_view.h"

#include "text.h"

#include <furi.h>
#include <gui/elements.h>

#define TEXT_WIDTH   120
#define LINE_HEIGHT  11
#define LINES_SHOWN  5
#define LINE_MAXIMUM 64

struct answer_view {
    View* view;
};

struct answer_model {
    const char* text;
    size_t first_line;
    size_t lines;
};

static size_t measure(void* context, char character) {
    return canvas_glyph_width(context, (uint8_t)character);
}

static void draw(Canvas* canvas, void* data) {
    struct answer_model* model = data;
    const char* text = model->text;
    size_t line = 0;

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    elements_slightly_rounded_frame(canvas, 0, 0, 124, 64);
    while(text && *text) {
        char shown[LINE_MAXIMUM];
        size_t length;
        const char* next = text_next_line(text, TEXT_WIDTH, measure, canvas, &length);

        if(line >= model->first_line && line < model->first_line + LINES_SHOWN) {
            size_t row = line - model->first_line;

            length = MIN(length, sizeof(shown) - 1);
            memcpy(shown, text, length);
            shown[length] = '\0';
            canvas_draw_str(canvas, 3, 11 + LINE_HEIGHT * row, shown);
        }
        text = next;
        line++;
    }
    model->lines = line;
    elements_scrollbar(canvas, model->first_line, line > LINES_SHOWN ? line - LINES_SHOWN + 1 : 0);
}

static bool input(InputEvent* event, void* context) {
    struct answer_view* answer = context;

    if(event->key != InputKeyUp && event->key != InputKeyDown) return false;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;
    with_view_model(
        answer->view,
        struct answer_model * model,
        {
            if(event->key == InputKeyUp && model->first_line > 0) model->first_line--;
            if(event->key == InputKeyDown && model->first_line + LINES_SHOWN < model->lines)
                model->first_line++;
        },
        true);
    return true;
}

struct answer_view* answer_view_alloc(void) {
    struct answer_view* answer = malloc(sizeof(*answer));

    answer->view = view_alloc();
    view_allocate_model(answer->view, ViewModelTypeLocking, sizeof(struct answer_model));
    view_set_context(answer->view, answer);
    view_set_draw_callback(answer->view, draw);
    view_set_input_callback(answer->view, input);
    return answer;
}

void answer_view_free(struct answer_view* answer) {
    view_free(answer->view);
    free(answer);
}

View* answer_view_get_view(struct answer_view* answer) {
    return answer->view;
}

void answer_view_set_text(struct answer_view* answer, const char* text) {
    with_view_model(
        answer->view,
        struct answer_model * model,
        {
            model->text = text;
            model->first_line = 0;
            model->lines = 0;
        },
        true);
}

void answer_view_update(struct answer_view* answer) {
    with_view_model(answer->view, struct answer_model * model, { UNUSED(model); }, true);
}
