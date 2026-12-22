#include "layout.h"

#include "font_cyrillic.h"

#include <furi.h>

// Как далеко назад искать начало абзаца. В двоичных файлах переводов строк может не быть
#define SCAN_LIMIT 1024u

static bool is_continuation(uint8_t byte) {
    return (byte & 0xC0) == 0x80;
}

// Длина символа UTF-8, начинающегося с pos. Неверная последовательность - по одному байту
static uint8_t utf8_size(Document* doc, uint32_t pos) {
    const uint8_t lead = document_get(doc, pos);
    uint8_t size = 1;
    if(lead >= 0xC2 && lead <= 0xDF) {
        size = 2;
    } else if((lead & 0xF0) == 0xE0) {
        size = 3;
    } else if(lead >= 0xF0 && lead <= 0xF4) {
        size = 4;
    }
    if(size > document_size(doc) - pos) return 1;
    for(uint8_t i = 1; i < size; i++) {
        if(!is_continuation(document_get(doc, pos + i))) return 1;
    }
    return size;
}

LayoutChar layout_char_at(Document* doc, uint32_t pos) {
    const uint8_t byte = document_get(doc, pos);
    LayoutChar ch = {.type = LayoutCharOther, .size = 1, .symbol = 0};
    if(byte >= 0x20 && byte < 0x7F) {
        ch.type = LayoutCharText;
        ch.symbol = byte;
    } else if(byte == '\n') {
        ch.type = LayoutCharNewline;
    } else if(byte == '\r' && document_get(doc, pos + 1) == '\n') {
        ch.type = LayoutCharNewline;
        ch.size = 2;
    } else if(byte == '\t') {
        ch.type = LayoutCharTab;
    } else if(byte >= 0x80) {
        ch.size = utf8_size(doc, pos);
        if(ch.size == 2) {
            const uint16_t code = (byte & 0x1F) << 6 | (document_get(doc, pos + 1) & 0x3F);
            if(font_cyrillic_has(code)) {
                ch.type = LayoutCharText;
                ch.symbol = code;
            }
        }
    }
    return ch;
}

uint32_t layout_align(Document* doc, uint32_t pos) {
    if(pos == 0 || pos >= document_size(doc)) return MIN(pos, document_size(doc));
    const uint8_t byte = document_get(doc, pos);
    if(byte == '\n') return document_get(doc, pos - 1) == '\r' ? pos - 1 : pos;
    if(is_continuation(byte)) {
        for(uint8_t back = 1; back <= 3 && back <= pos; back++) {
            if(is_continuation(document_get(doc, pos - back))) continue;
            return utf8_size(doc, pos - back) > back ? pos - back : pos;
        }
    }
    return pos;
}

uint32_t layout_char_before(Document* doc, uint32_t pos) {
    return pos ? layout_align(doc, pos - 1) : 0;
}

uint8_t layout_char_width(LayoutChar ch, uint8_t column) {
    if(ch.type == LayoutCharNewline) return 0;
    if(ch.type == LayoutCharTab) return LAYOUT_TAB - column % LAYOUT_TAB;
    return 1;
}

LayoutRow layout_row(Document* doc, uint32_t start) {
    const uint32_t size = document_size(doc);
    uint32_t pos = start;
    uint8_t column = 0;
    while(pos < size) {
        const LayoutChar ch = layout_char_at(doc, pos);
        if(ch.type == LayoutCharNewline) {
            return (LayoutRow){.end = pos + ch.size, .newline = true};
        }
        column += layout_char_width(ch, column);
        if(column > LAYOUT_COLUMNS) break;
        pos += ch.size;
    }
    return (LayoutRow){.end = pos, .newline = false};
}

// Начало абзаца, содержащего pos. false - в пределах SCAN_LIMIT не нашлось
static bool find_line_start(Document* doc, uint32_t pos, uint32_t* start) {
    const uint32_t limit = pos > SCAN_LIMIT ? pos - SCAN_LIMIT : 0;
    while(pos > limit) {
        if(document_get(doc, pos - 1) == '\n') break;
        pos--;
    }
    *start = pos;
    return pos == 0 || pos > limit || document_get(doc, pos - 1) == '\n';
}

uint32_t layout_row_start(Document* doc, uint32_t pos) {
    pos = layout_align(doc, pos);
    uint32_t start;
    if(!find_line_start(doc, pos, &start)) return pos;
    while(true) {
        const LayoutRow row = layout_row(doc, start);
        if(pos < row.end || (row.end >= document_size(doc) && !row.newline)) return start;
        start = row.end;
    }
}

uint32_t layout_row_before(Document* doc, uint32_t start) {
    if(start == 0) return 0;
    const uint32_t last = layout_char_before(doc, start);
    uint32_t row_start;
    if(find_line_start(doc, last, &row_start)) {
        while(true) {
            const uint32_t end = layout_row(doc, row_start).end;
            if(end >= start) return row_start;
            row_start = end;
        }
    }
    // Очень длинная строка: отступаем ровно на ширину экрана
    uint32_t pos = start;
    for(uint8_t i = 0; i < LAYOUT_COLUMNS; i++) {
        pos = layout_char_before(doc, pos);
    }
    return pos;
}

uint8_t layout_column(Document* doc, uint32_t start, uint32_t pos) {
    uint8_t column = 0;
    while(start < pos) {
        const LayoutChar ch = layout_char_at(doc, start);
        column += layout_char_width(ch, column);
        start += ch.size;
    }
    return column;
}

uint32_t layout_position(Document* doc, uint32_t start, uint8_t column) {
    const LayoutRow row = layout_row(doc, start);
    uint32_t pos = start;
    uint8_t current = 0;
    while(pos < row.end) {
        const LayoutChar ch = layout_char_at(doc, pos);
        // За перевод строки не заходим, как и на начало следующей строки экрана
        if(ch.type == LayoutCharNewline) break;
        current += layout_char_width(ch, current);
        if(current > column) break;
        if(pos + ch.size == row.end && row.end < document_size(doc)) break;
        pos += ch.size;
    }
    return pos;
}
