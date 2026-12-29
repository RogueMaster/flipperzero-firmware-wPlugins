/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris */

#include "keyboard.h"

#include <ctype.h>
#include <string.h>

#define COUNT(array) (sizeof(array) / sizeof((array)[0]))

static const struct keyboard_key first_row[] = {
    {'q', 2, 37},
    {'w', 11, 37},
    {'e', 20, 37},
    {'r', 29, 37},
    {'t', 38, 37},
    {'y', 47, 37},
    {'u', 56, 37},
    {'i', 65, 37},
    {'o', 74, 37},
    {'p', 83, 37},
    {'0', 92, 37},
    {'1', 101, 37},
    {'2', 111, 37},
    {'3', 121, 37},
};

static const struct keyboard_key second_row[] = {
    {'a', 2, 49},
    {'s', 11, 49},
    {'d', 20, 49},
    {'f', 29, 49},
    {'g', 38, 49},
    {'h', 47, 49},
    {'j', 56, 49},
    {'k', 65, 49},
    {'l', 74, 49},
    {KEYBOARD_DELETE, 83, 41},
    {'4', 101, 49},
    {'5', 111, 49},
    {'6', 121, 49},
};

static const struct keyboard_key third_row[] = {
    {'z', 2, 61},
    {'x', 11, 61},
    {'c', 20, 61},
    {'v', 29, 61},
    {'b', 38, 61},
    {'n', 47, 61},
    {'m', 56, 61},
    {' ', 65, 61},
    {KEYBOARD_ENTER, 75, 52},
    {'7', 101, 61},
    {'8', 111, 61},
    {'9', 121, 61},
};

static const struct {
    const struct keyboard_key* keys;
    size_t count;
} rows[KEYBOARD_ROWS] = {
    {first_row, COUNT(first_row)},
    {second_row, COUNT(second_row)},
    {third_row, COUNT(third_row)},
};

const struct keyboard_key* keyboard_row(uint8_t row, size_t* count) {
    *count = rows[row].count;
    return rows[row].keys;
}

void keyboard_reset(struct keyboard* keyboard) {
    memset(keyboard, 0, sizeof(*keyboard));
    keyboard->replace = true;
}

bool keyboard_is_upper(const struct keyboard* keyboard) {
    return keyboard->replace || keyboard->text[0] == '\0';
}

/* The key of another row that is the nearest to the selected one. */
static uint8_t nearest(const struct keyboard* keyboard, uint8_t row) {
    int x = rows[keyboard->row].keys[keyboard->column].x;
    size_t best = 0;
    int least = 256;

    for(size_t i = 0; i < rows[row].count; i++) {
        int distance = rows[row].keys[i].x - x;

        if(distance < 0) distance = -distance;
        if(distance < least) {
            least = distance;
            best = i;
        }
    }
    return (uint8_t)best;
}

void keyboard_move(struct keyboard* keyboard, enum keyboard_move move) {
    uint8_t last = (uint8_t)(rows[keyboard->row].count - 1);

    switch(move) {
    case KEYBOARD_LEFT:
        keyboard->column = keyboard->column ? keyboard->column - 1 : last;
        break;
    case KEYBOARD_RIGHT:
        keyboard->column = keyboard->column < last ? keyboard->column + 1 : 0;
        break;
    case KEYBOARD_UP:
        if(keyboard->row > 0) {
            keyboard->column = nearest(keyboard, keyboard->row - 1);
            keyboard->row--;
        }
        break;
    case KEYBOARD_DOWN:
        if(keyboard->row < KEYBOARD_ROWS - 1) {
            keyboard->column = nearest(keyboard, keyboard->row + 1);
            keyboard->row++;
        }
        break;
    }
}

void keyboard_delete(struct keyboard* keyboard) {
    size_t length = strlen(keyboard->text);

    if(keyboard->replace)
        keyboard->text[0] = '\0';
    else if(length > 0)
        keyboard->text[length - 1] = '\0';
    keyboard->replace = false;
}

bool keyboard_press(struct keyboard* keyboard) {
    char key = rows[keyboard->row].keys[keyboard->column].character;
    char question[TEXT_QUESTION_SIZE];
    size_t length;

    if(key == KEYBOARD_ENTER) return text_normalize(keyboard->text, question) > 0;
    if(key == KEYBOARD_DELETE) {
        keyboard_delete(keyboard);
        return false;
    }
    if(keyboard_is_upper(keyboard)) {
        keyboard->text[0] = '\0';
        key = (char)toupper((unsigned char)key);
    }
    keyboard->replace = false;
    length = strlen(keyboard->text);
    if(length < sizeof(keyboard->text) - 1) {
        keyboard->text[length] = key;
        keyboard->text[length + 1] = '\0';
    }
    return false;
}
