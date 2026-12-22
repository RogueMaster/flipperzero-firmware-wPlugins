#pragma once

#include <stdint.h>

// Экранная клавиатура. В стандартной клавиатуре прошивки нет знаков препинания,
// а здесь есть все печатные символы ASCII

#define KEYBOARD_ROWS        3u
#define KEYBOARD_COLUMNS     13u // 12 символов и столбец служебных кнопок
#define KEYBOARD_COLUMN_FUNC (KEYBOARD_COLUMNS - 1u)
#define KEYBOARD_PAGES       2u

typedef enum {
    KeyboardRowPage, // Буквы / цифры и знаки
    KeyboardRowDelete,
    KeyboardRowReturn,
} KeyboardFuncRow;

// Заглавные буквы вводятся удержанием OK, поэтому отдельной страницы для них нет
static const char keyboard_pages[KEYBOARD_PAGES][KEYBOARD_ROWS][KEYBOARD_COLUMN_FUNC + 1] = {
    {"qwertyuiop-/", "asdfghjkl:'=", "zxcvbnm_,.? "},
    {"1234567890.-", "!\"#$%&()*+;@", "<>[]{}\\^`|~ "},
};

// Подпись кнопки - название страницы, на которую она переключит
static const char* const keyboard_next_page[KEYBOARD_PAGES] = {"123", "abc"};
