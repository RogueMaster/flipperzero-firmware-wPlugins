/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris */

#include "check.h"
#include "keyboard.h"

#include <string.h>

static bool press(struct keyboard* keyboard, char character) {
    for(uint8_t row = 0; row < KEYBOARD_ROWS; row++) {
        size_t count;
        const struct keyboard_key* keys = keyboard_row(row, &count);

        for(size_t i = 0; i < count; i++) {
            if(keys[i].character != character) continue;
            keyboard->row = row;
            keyboard->column = (uint8_t)i;
            return keyboard_press(keyboard);
        }
    }
    CHECK(!"no such key");
    return false;
}

static void write_text(struct keyboard* keyboard, const char* text) {
    for(; *text; text++)
        CHECK(!press(keyboard, *text));
}

static void test_the_first_letter_is_in_uppercase(void) {
    struct keyboard keyboard;

    keyboard_reset(&keyboard);
    CHECK(keyboard_is_upper(&keyboard));
    write_text(&keyboard, "is it 5v");
    CHECK(strcmp(keyboard.text, "Is it 5v") == 0);
    CHECK(!keyboard_is_upper(&keyboard));
}

static void test_a_question_is_sent_once_it_is_written(void) {
    struct keyboard keyboard;

    keyboard_reset(&keyboard);
    CHECK(!press(&keyboard, KEYBOARD_ENTER));
    write_text(&keyboard, " ");
    CHECK(!press(&keyboard, KEYBOARD_ENTER));
    write_text(&keyboard, "a");
    CHECK(press(&keyboard, KEYBOARD_ENTER));
}

static void test_the_question_is_edited_or_replaced(void) {
    struct keyboard keyboard;

    keyboard_reset(&keyboard);
    write_text(&keyboard, "abc");
    press(&keyboard, KEYBOARD_DELETE);
    CHECK(strcmp(keyboard.text, "Ab") == 0);
    keyboard.replace = true;
    write_text(&keyboard, "xy");
    CHECK(strcmp(keyboard.text, "Xy") == 0);
    keyboard.replace = true;
    press(&keyboard, KEYBOARD_DELETE);
    CHECK(keyboard.text[0] == '\0');
    press(&keyboard, KEYBOARD_DELETE);
    CHECK(keyboard.text[0] == '\0');
}

static void test_a_question_has_a_longest_length(void) {
    struct keyboard keyboard;

    keyboard_reset(&keyboard);
    for(int i = 0; i < 2 * TEXT_QUESTION_SIZE; i++)
        press(&keyboard, 'a');
    CHECK(strlen(keyboard.text) == TEXT_QUESTION_SIZE - 1);
}

static void test_moves_stay_on_the_keys(void) {
    struct keyboard keyboard;

    keyboard_reset(&keyboard);
    keyboard_move(&keyboard, KEYBOARD_LEFT);
    CHECK(keyboard.column == 13);
    keyboard_move(&keyboard, KEYBOARD_UP);
    CHECK(keyboard.row == 0);
    /* From 3 to 6, then to 9: the keys that are under it. */
    keyboard_move(&keyboard, KEYBOARD_DOWN);
    CHECK(keyboard.row == 1 && keyboard.column == 12);
    keyboard_move(&keyboard, KEYBOARD_DOWN);
    CHECK(keyboard.row == 2 && keyboard.column == 11);
    keyboard_move(&keyboard, KEYBOARD_DOWN);
    CHECK(keyboard.row == 2);
    keyboard_move(&keyboard, KEYBOARD_RIGHT);
    CHECK(keyboard.column == 0);
}

int main(void) {
    test_the_first_letter_is_in_uppercase();
    test_a_question_is_sent_once_it_is_written();
    test_the_question_is_edited_or_replaced();
    test_a_question_has_a_longest_length();
    test_moves_stay_on_the_keys();
    puts("keyboard: ok");
    return 0;
}
