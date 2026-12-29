/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris */

#include "question_view.h"

#include "keyboard.h"

#include <furi.h>
#include <gui/elements.h>

#define TITLE_SIZE 32
#define TEXT_WIDTH 120

struct question_view {
    View* view;
    question_view_fn sent;
    void* context;
};

struct question_model {
    char title[TITLE_SIZE];
    struct keyboard keyboard;
};

static void draw_text(Canvas* canvas, const struct keyboard* keyboard) {
    const char* text = keyboard->text;
    size_t room = TEXT_WIDTH;
    int32_t x = 4;

    elements_slightly_rounded_frame(canvas, 1, 12, 126, 15);
    if(canvas_string_width(canvas, text) > room) {
        canvas_draw_str(canvas, x, 22, "...");
        x += 6;
        room -= 8;
    }
    while(canvas_string_width(canvas, text) > room)
        text++;

    size_t width = canvas_string_width(canvas, text);

    if(keyboard->replace) {
        elements_slightly_rounded_box(canvas, x - 1, 14, width + 2, 10);
        canvas_set_color(canvas, ColorWhite);
    } else {
        canvas_draw_str(canvas, x + width + 1, 22, "|");
        canvas_draw_str(canvas, x + width + 2, 22, "|");
    }
    canvas_draw_str(canvas, x, 22, text);
    canvas_set_color(canvas, ColorBlack);
}

/* A key that is a box, filled when it is selected. */
static void draw_box_key(Canvas* canvas, const struct keyboard_key* key, bool selected) {
    bool enter = key->character == KEYBOARD_ENTER;
    size_t width = enter ? 24 : 16;
    size_t height = enter ? 11 : 9;

    if(selected) {
        elements_slightly_rounded_box(canvas, key->x, key->y, width, height);
        canvas_set_color(canvas, ColorWhite);
    } else {
        elements_slightly_rounded_frame(canvas, key->x, key->y, width, height);
    }
    if(enter) {
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, key->x + 5, key->y + 9, "ask");
        canvas_set_font(canvas, FontKeyboard);
    } else {
        canvas_draw_box(canvas, key->x + 2, key->y + 4, 12, 1);
        canvas_draw_box(canvas, key->x + 3, key->y + 3, 2, 3);
        canvas_draw_box(canvas, key->x + 4, key->y + 2, 1, 5);
    }
}

static void draw_key(Canvas* canvas, const struct keyboard_key* key, bool selected, bool upper) {
    char character = key->character;

    if(character == KEYBOARD_ENTER || character == KEYBOARD_DELETE) {
        draw_box_key(canvas, key, selected);
        return;
    }
    if(selected) {
        canvas_draw_box(canvas, key->x - 1, key->y - 8, 7, 10);
        canvas_set_color(canvas, ColorWhite);
    }
    if(character == ' ') {
        canvas_draw_box(canvas, key->x, key->y - 3, 1, 3);
        canvas_draw_box(canvas, key->x, key->y - 1, 5, 1);
        canvas_draw_box(canvas, key->x + 4, key->y - 3, 1, 3);
        return;
    }
    if(upper && character >= 'a' && character <= 'z') character = (char)(character - 'a' + 'A');
    canvas_draw_glyph(canvas, key->x, key->y, (uint8_t)character);
}

static void draw(Canvas* canvas, void* data) {
    const struct question_model* model = data;
    const struct keyboard* keyboard = &model->keyboard;

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 2, 8, model->title);
    draw_text(canvas, keyboard);

    canvas_set_font(canvas, FontKeyboard);
    for(uint8_t row = 0; row < KEYBOARD_ROWS; row++) {
        size_t count;
        const struct keyboard_key* keys = keyboard_row(row, &count);

        for(size_t i = 0; i < count; i++) {
            draw_key(
                canvas,
                &keys[i],
                row == keyboard->row && i == keyboard->column,
                keyboard_is_upper(keyboard));
            canvas_set_color(canvas, ColorBlack);
        }
    }
}

/* Returns true when the question has to be sent. */
static bool handle_key(struct keyboard* keyboard, const InputEvent* event) {
    switch(event->key) {
    case InputKeyUp:
        keyboard_move(keyboard, KEYBOARD_UP);
        return false;
    case InputKeyDown:
        keyboard_move(keyboard, KEYBOARD_DOWN);
        return false;
    case InputKeyLeft:
        keyboard_move(keyboard, KEYBOARD_LEFT);
        return false;
    case InputKeyRight:
        keyboard_move(keyboard, KEYBOARD_RIGHT);
        return false;
    default:
        return keyboard_press(keyboard);
    }
}

static bool input(InputEvent* event, void* context) {
    struct question_view* question = context;
    bool send = false;

    /* The back key goes to the application. */
    if(event->key == InputKeyBack) return false;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;
    with_view_model(
        question->view,
        struct question_model * model,
        {
            struct keyboard* keyboard = &model->keyboard;
            size_t count;
            char key = keyboard_row(keyboard->row, &count)[keyboard->column].character;

            /* Held, OK only deletes: it would send many times. */
            if(event->key != InputKeyOk || event->type == InputTypeShort || key == KEYBOARD_DELETE)
                send = handle_key(keyboard, event);
        },
        true);
    /* Without the lock of the model, which the callback may need. */
    if(send) question->sent(question->context);
    return true;
}

struct question_view* question_view_alloc(question_view_fn sent, void* context) {
    struct question_view* question = malloc(sizeof(*question));

    question->sent = sent;
    question->context = context;
    question->view = view_alloc();
    view_allocate_model(question->view, ViewModelTypeLocking, sizeof(struct question_model));
    view_set_context(question->view, question);
    view_set_draw_callback(question->view, draw);
    view_set_input_callback(question->view, input);
    question_view_reset(question, "");
    return question;
}

void question_view_free(struct question_view* question) {
    view_free(question->view);
    free(question);
}

View* question_view_get_view(struct question_view* question) {
    return question->view;
}

void question_view_reset(struct question_view* question, const char* title) {
    with_view_model(
        question->view,
        struct question_model * model,
        {
            strlcpy(model->title, title, sizeof(model->title));
            keyboard_reset(&model->keyboard);
        },
        true);
}

void question_view_edit(struct question_view* question) {
    with_view_model(
        question->view, struct question_model * model, { model->keyboard.replace = true; }, true);
}

void question_view_read(struct question_view* question, char* text) {
    with_view_model(
        question->view,
        struct question_model * model,
        { strlcpy(text, model->keyboard.text, TEXT_QUESTION_SIZE); },
        false);
}
