/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris */

/*
 * The keyboard of the questions: its keys, the selected one, and the text.
 * Nothing here needs the Flipper.
 */
#ifndef KEYBOARD_H
#define KEYBOARD_H

#include "text.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define KEYBOARD_ROWS   3
#define KEYBOARD_DELETE '\b'
#define KEYBOARD_ENTER  '\r'

/* A key, and where it is drawn: the baseline of a character, else its top. */
struct keyboard_key {
    char character;
    uint8_t x;
    uint8_t y;
};

enum keyboard_move {
    KEYBOARD_UP,
    KEYBOARD_DOWN,
    KEYBOARD_LEFT,
    KEYBOARD_RIGHT,
};

struct keyboard {
    char text[TEXT_QUESTION_SIZE];
    /* The next key replaces the whole text. */
    bool replace;
    uint8_t row;
    uint8_t column;
};

/* The keys of a row. *count gets their number. */
const struct keyboard_key* keyboard_row(uint8_t row, size_t* count);

/* Empties the text and selects the first key. */
void keyboard_reset(struct keyboard* keyboard);

/* Whether the next letter is written in uppercase. */
bool keyboard_is_upper(const struct keyboard* keyboard);

void keyboard_move(struct keyboard* keyboard, enum keyboard_move move);

/* Removes the last character, or the whole text when it is to be replaced. */
void keyboard_delete(struct keyboard* keyboard);

/* Presses the selected key. Returns true when the text has to be sent. */
bool keyboard_press(struct keyboard* keyboard);

#endif
