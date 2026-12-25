#pragma once

// Экраны программы. Заголовки, кнопки, строки списка и выделение рисует Ink (папка ink)

#include <gui/canvas.h>

#include "ink/ink.h"
#include "layout.h"

#define TEXT_ROWS        5u // Строк на экране при просмотре и перемещении курсора
#define TEXT_ROWS_TYPING 2u // Столько же, когда снизу открыта клавиатура
#define HEX_COLUMNS      4u // Байт в строке HEX
#define LIST_ROWS        INK_ROWS_KEYS // Строк списка файлов на экране
#define LABEL_LENGTH     48u // С запасом: по ширине экрана подпись обрежет отрисовка

#define CHAR_OTHER 0x7F // Метка символа, которого нет в шрифте

typedef enum {
    START, // Стартовый экран
    VIEWING, // Просмотр файла
    EDITING, // Перемещение курсора по тексту или байтам
    TYPING, // Ввод: клавиатура в тексте, изменение байта в HEX
    SAVING, // Идёт запись, кнопки не действуют
    INSTRUCTION,
    BROWSING, // Выбор файла или папки для нового файла
    LOADING, // Читается большая папка, кнопки не действуют
    NAMING, // Ввод имени нового файла
} DrawMode;

// Всё, что нужно для отрисовки. Рисует поток GUI, а файл читает поток программы,
// поэтому программа заранее готовит содержимое экрана
typedef struct {
    DrawMode mode;
    bool hex;
    bool modified;
    bool scrollable; // Файл не помещается на экран целиком
    uint16_t name[LABEL_LENGTH + 1]; // Коды Unicode
    uint8_t percent;
    uint8_t busy_phase;

    uint8_t row_count;
    union {
        uint16_t text[TEXT_ROWS][LAYOUT_COLUMNS + 1]; // Коды Unicode
        uint8_t bytes[TEXT_ROWS][HEX_COLUMNS];
        struct {
            uint16_t labels[LIST_ROWS][LABEL_LENGTH + 1];
            bool folders[LIST_ROWS];
        };
    };
    uint16_t path[LABEL_LENGTH + 1]; // Открытая папка
    InkList list;
    uint16_t entry_count;
    bool creating;
    bool is_root;
    bool is_folder; // Выбрана папка, а не файл

    uint32_t offset; // Смещение первого байта на экране HEX
    uint8_t byte_count;

    uint8_t cursor_row;
    uint8_t cursor_column;
    uint8_t nibble;

    uint8_t key_page;
    uint8_t key_row;
    uint8_t key_column;
} Frame;

void screens_draw(Canvas* canvas, const Frame* frame);
