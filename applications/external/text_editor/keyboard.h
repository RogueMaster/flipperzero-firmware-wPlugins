#pragma once

#include <stdint.h>
#include <stdbool.h>

// Экранная клавиатура. В стандартной клавиатуре прошивки нет знаков препинания и русских
// букв, а здесь есть все печатные символы ASCII и весь русский алфавит

#define KEYBOARD_ROWS        3u
#define KEYBOARD_COLUMNS     13u // 12 символов и столбец служебных кнопок
#define KEYBOARD_COLUMN_FUNC (KEYBOARD_COLUMNS - 1u)

typedef enum {
    KeyboardRowPage, // Латиница / цифры и знаки / кириллица
    KeyboardRowDelete,
    KeyboardRowReturn,
} KeyboardFuncRow;

typedef enum {
    KeyboardPageLatin,
    KeyboardPageDigits,
    KeyboardPageCyrillic,
    KEYBOARD_PAGES,
} KeyboardPage;

// Коды Unicode. Заглавные буквы вводятся удержанием OK, поэтому страниц для них нет
static const uint16_t keyboard_pages[KEYBOARD_PAGES][KEYBOARD_ROWS][KEYBOARD_COLUMN_FUNC + 1] = {
    {u"qwertyuiop-/", u"asdfghjkl:'=", u"zxcvbnm_,.? "},
    {u"1234567890.-", u"!\"#$%&()*+;@", u"<>[]{}\\^`|~ "},
    {u"йцукенгшщзхъ", u"фывапролджэё", u"ячсмитьбю., "},
};

static const uint16_t keyboard_page_names[KEYBOARD_PAGES][4] = {u"ABC", u"123", u"АБВ"};

// Страница, на которую переключит кнопка. В именах файлов русских букв быть не может:
// прошивка хранит имена без Unicode, и на компьютере они бы не читались
static inline uint8_t keyboard_next_page(uint8_t page, bool naming) {
    page = (page + 1) % KEYBOARD_PAGES;
    return naming && page == KeyboardPageCyrillic ? KeyboardPageLatin : page;
}

// Заглавная буква, у остальных символов - они же
static inline uint16_t keyboard_capital(uint16_t symbol) {
    if((symbol >= 'a' && symbol <= 'z') || (symbol >= 0x0430 && symbol <= 0x044F)) {
        return symbol - 0x20;
    }
    return symbol == 0x0451 ? 0x0401 : symbol; // ё
}
