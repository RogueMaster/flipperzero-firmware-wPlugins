#pragma once

// Раскладка текста по строкам экрана. Шрифт моноширинный, перенос - по ширине экрана

#include "document.h"

#define LAYOUT_COLUMNS 20u
#define LAYOUT_TAB     4u

typedef enum {
    LayoutCharText, // Символ, который можно показать: ASCII или кириллица
    LayoutCharTab,
    LayoutCharNewline, // \n или \r\n
    LayoutCharOther, // Символ, которого нет в шрифте
} LayoutCharType;

typedef struct {
    LayoutCharType type;
    uint8_t size; // Сколько байт занимает в файле
    uint16_t symbol; // Код Unicode для LayoutCharText
} LayoutChar;

typedef struct {
    uint32_t end; // Начало следующей строки
    bool newline; // Строка закончилась переводом строки
} LayoutRow;

// Символ, который начинается с pos (pos < document_size)
LayoutChar layout_char_at(Document* doc, uint32_t pos);

// Начало символа, который стоит перед pos
uint32_t layout_char_before(Document* doc, uint32_t pos);

// Сдвинуть pos к началу символа, внутри которого он находится
uint32_t layout_align(Document* doc, uint32_t pos);

// Сколько колонок занимает символ, если он стоит в колонке column
uint8_t layout_char_width(LayoutChar ch, uint8_t column);

LayoutRow layout_row(Document* doc, uint32_t start);

// Начало строки экрана, в которой находится pos
uint32_t layout_row_start(Document* doc, uint32_t pos);

// Начало предыдущей строки экрана; start - начало текущей
uint32_t layout_row_before(Document* doc, uint32_t start);

// Колонка, в которой стоит pos, и наоборот - позиция для колонки
uint8_t layout_column(Document* doc, uint32_t start, uint32_t pos);
uint32_t layout_position(Document* doc, uint32_t start, uint8_t column);
