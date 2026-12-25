#include "screens.h"
#include "keyboard.h"
#include "font_cyrillic.h"

#include <furi.h>

#define ROW_HEIGHT   9
#define FOCUS_HEIGHT 10 // На 1 px выше строки, иначе сливается верх цифр
#define SYMBOL_WIDTH 6
#define TEXT_X       2

#define KEYBOARD_X          2
#define KEYBOARD_Y          37
#define KEYBOARD_CELL_WIDTH 8

#ifndef FAP_VERSION
#define FAP_VERSION "2.5"
#endif

// ********************
// Текст с кириллицей
// ********************
// Шрифты Ink знают только ASCII. Строки с другими символами рисуем своим моноширинным

// Символ моноширинным шрифтом; y - нижняя линия букв
static void draw_symbol(Canvas* canvas, int32_t x, int32_t y, uint16_t symbol) {
    if(symbol == CHAR_OTHER) {
        canvas_draw_frame(canvas, x, y - 6, 5, 6);
    } else if(symbol > 0xFF) {
        canvas_set_custom_u8g2_font(canvas, font_cyrillic);
        canvas_draw_glyph(canvas, x, y, symbol);
        canvas_set_font(canvas, FontKeyboard);
    } else if(symbol != ' ') {
        canvas_draw_glyph(canvas, x, y, symbol);
    }
}

static size_t count_symbols(const uint16_t* symbols) {
    size_t count = 0;
    while(symbols[count])
        count++;
    return count;
}

// Перевести в строку для шрифтов Ink. false - есть символы, которых в них нет
static bool to_ascii(const uint16_t* symbols, char* out) {
    size_t i = 0;
    for(; symbols[i]; i++) {
        if(symbols[i] < ' ' || symbols[i] >= CHAR_OTHER) return false;
        out[i] = (char)symbols[i];
    }
    out[i] = '\0';
    return true;
}

// Своя подпись не шире width. От пути важнее конец, от имени - начало
static void draw_label(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    int32_t width,
    const uint16_t* symbols,
    bool keep_end) {
    const size_t count = count_symbols(symbols);
    const size_t room = (width + 1) / SYMBOL_WIDTH;
    canvas_set_font(canvas, FontKeyboard);
    if(count <= room) {
        for(size_t i = 0; i < count; i++) {
            draw_symbol(canvas, x + i * SYMBOL_WIDTH, y, symbols[i]);
        }
        return;
    }
    const size_t shown = room - 2;
    const uint16_t* part = keep_end ? symbols + count - shown : symbols;
    canvas_draw_str(canvas, keep_end ? x : x + (int32_t)shown * SYMBOL_WIDTH, y, "..");
    for(size_t i = 0; i < shown; i++) {
        draw_symbol(canvas, x + (i + (keep_end ? 2 : 0)) * SYMBOL_WIDTH, y, part[i]);
    }
}

// *********
// Заголовки
// *********
static void draw_file_header(Canvas* canvas, const Frame* frame) {
    char info[16];
    const char* kind = frame->hex ? "HEX" : "TXT";
    if(frame->mode == VIEWING) {
        snprintf(info, sizeof(info), "%s %u%%", kind, frame->percent);
    } else {
        snprintf(info, sizeof(info), "%sEDIT %s", frame->modified ? "*" : "", kind);
    }

    char name[LABEL_LENGTH + 1];
    if(to_ascii(frame->name, name)) {
        ink_header(canvas, name, info);
        return;
    }
    ink_header(canvas, NULL, info);
    canvas_set_font(canvas, FontSecondary);
    const int32_t used = canvas_string_width(canvas, info);
    draw_label(canvas, 2, 10, INK_W - 8 - used, frame->name, false);
}

static void draw_path_header(Canvas* canvas, const Frame* frame) {
    char path[LABEL_LENGTH + 3];
    if(!to_ascii(frame->path, path + 2)) {
        ink_header(canvas, NULL, NULL);
        draw_label(canvas, 2, 10, INK_W - 4, frame->path, true);
        return;
    }
    // Ink обрезает конец, а от длинного пути он нужнее начала
    char* start = path + 2;
    canvas_set_font(canvas, FontPrimary);
    if(canvas_string_width(canvas, start) > INK_W - 4) {
        do {
            start++;
            start[-1] = '.';
            start[-2] = '.';
        } while(canvas_string_width(canvas, start - 2) > INK_W - 4);
        start -= 2;
    }
    ink_header(canvas, start, NULL);
}

// *****************
// Содержимое файла
// *****************
static int32_t text_row_y(uint8_t row) {
    return INK_BODY_Y + ROW_HEIGHT * row;
}

static void draw_text(Canvas* canvas, const Frame* frame) {
    canvas_set_font(canvas, FontKeyboard);
    for(uint8_t row = 0; row < frame->row_count; row++) {
        for(uint8_t column = 0; frame->text[row][column]; column++) {
            draw_symbol(
                canvas,
                TEXT_X + column * SYMBOL_WIDTH,
                text_row_y(row) + 8,
                frame->text[row][column]);
        }
    }

    if(frame->mode != VIEWING) {
        // Курсор стоит между символами
        const int32_t x = TEXT_X - 1 + frame->cursor_column * SYMBOL_WIDTH;
        const int32_t y = text_row_y(frame->cursor_row);
        canvas_draw_line(canvas, x, y, x, y + 8);
        canvas_draw_line(canvas, x - 1, y, x + 1, y);
        canvas_draw_line(canvas, x - 1, y + 8, x + 1, y + 8);
    }
}

static void draw_hex(Canvas* canvas, const Frame* frame) {
    const int32_t bytes_x = 42, byte_width = 14, symbols_x = 100;
    char text[12];
    canvas_set_font(canvas, FontKeyboard);
    for(uint8_t row = 0; row < frame->row_count; row++) {
        const int32_t y = text_row_y(row) + 8;
        snprintf(text, sizeof(text), "%06lX", (unsigned long)(frame->offset + row * HEX_COLUMNS));
        canvas_draw_str(canvas, TEXT_X, y, text + (strlen(text) - 6));

        for(uint8_t column = 0; column < HEX_COLUMNS; column++) {
            const uint8_t index = row * HEX_COLUMNS + column;
            if(index >= frame->byte_count) break;
            const uint8_t byte = frame->bytes[row][column];
            const bool printable = byte >= 0x20 && byte < 0x7F;
            snprintf(text, sizeof(text), "%02X", byte);
            canvas_draw_str(canvas, bytes_x + column * byte_width, y, text);
            canvas_draw_glyph(
                canvas, symbols_x + column * SYMBOL_WIDTH, y, printable ? (char)byte : '.');
        }
    }

    if(frame->mode != VIEWING) {
        const int32_t x = bytes_x + frame->cursor_column * byte_width;
        const int32_t y = text_row_y(frame->cursor_row);
        // Место для нового байта в конце файла
        if(frame->cursor_row * HEX_COLUMNS + frame->cursor_column >= frame->byte_count) {
            canvas_draw_str(canvas, x, y + 8, "++");
        }
        if(frame->mode == TYPING) {
            // Выделена только та цифра, которая меняется
            ink_focus(canvas, x - 1 + frame->nibble * SYMBOL_WIDTH, y, 7, FOCUS_HEIGHT);
        } else {
            ink_focus(canvas, x - 1, y, 13, FOCUS_HEIGHT);
        }
    }
}

static void draw_keyboard(Canvas* canvas, const Frame* frame) {
    const int32_t func_x = KEYBOARD_X + KEYBOARD_COLUMN_FUNC * KEYBOARD_CELL_WIDTH + 7;
    canvas_set_font(canvas, FontKeyboard);
    canvas_draw_line(canvas, 0, KEYBOARD_Y - 2, INK_W - 1, KEYBOARD_Y - 2);
    for(uint8_t row = 0; row < KEYBOARD_ROWS; row++) {
        const int32_t y = KEYBOARD_Y + ROW_HEIGHT * row;
        for(uint8_t column = 0; column < KEYBOARD_COLUMN_FUNC; column++) {
            const int32_t x = KEYBOARD_X + column * KEYBOARD_CELL_WIDTH;
            const uint16_t symbol = keyboard_pages[frame->key_page][row][column];
            if(symbol == ' ') {
                // Пробел рисуем скобкой, иначе кнопки не видно
                canvas_draw_line(canvas, x, y + 6, x + 5, y + 6);
                canvas_draw_line(canvas, x, y + 4, x, y + 6);
                canvas_draw_line(canvas, x + 5, y + 4, x + 5, y + 6);
            } else {
                draw_symbol(canvas, x, y + 7, symbol);
            }
        }
        const bool naming = frame->mode == NAMING;
        const uint16_t* label =
            row == KeyboardRowPage ?
                keyboard_page_names[keyboard_next_page(frame->key_page, naming)] :
            row == KeyboardRowDelete ? u"DEL" :
            naming                   ? u"OK" :
                                       u"RET";
        for(uint8_t i = 0; label[i]; i++) {
            draw_symbol(canvas, func_x + 1 + i * SYMBOL_WIDTH, y + 7, label[i]);
        }
    }

    const int32_t y = KEYBOARD_Y + ROW_HEIGHT * frame->key_row - 1;
    if(frame->key_column == KEYBOARD_COLUMN_FUNC) {
        ink_focus(canvas, func_x - 1, y, 21, FOCUS_HEIGHT);
    } else {
        const int32_t x = KEYBOARD_X + frame->key_column * KEYBOARD_CELL_WIDTH;
        ink_focus(canvas, x - 1, y, KEYBOARD_CELL_WIDTH, FOCUS_HEIGHT);
    }
}

static void draw_file(Canvas* canvas, const Frame* frame) {
    draw_file_header(canvas, frame);
    if(frame->hex) {
        draw_hex(canvas, frame);
    } else {
        draw_text(canvas, frame);
    }
    if(frame->mode == TYPING && !frame->hex) {
        draw_keyboard(canvas, frame);
    } else if(frame->scrollable) {
        // Полоса Ink считает строки, а у нас проценты: 101 положение, от 0 до 100
        const InkList place = {.offset = frame->percent};
        ink_scrollbar(canvas, &place, 100 + INK_ROWS, INK_ROWS);
    }
}

// *************
// Список файлов
// *************
static void draw_list(Canvas* canvas, const Frame* frame) {
    draw_path_header(canvas, frame);

    const bool scrollbar = frame->entry_count > LIST_ROWS;
    const uint8_t selected = frame->list.selected - frame->list.offset;
    for(uint8_t row = 0; row < frame->row_count; row++) {
        const InkGlyph glyph = frame->folders[row] ? InkGlyphFolder : InkGlyphFile;
        char label[LABEL_LENGTH + 1];
        if(to_ascii(frame->labels[row], label)) {
            ink_row(canvas, row, row == selected, glyph, label, NULL, scrollbar);
            continue;
        }
        // Такая же строка, но своим шрифтом
        const int32_t y = INK_BODY_Y + row * INK_ROW_H;
        const int32_t width = scrollbar ? INK_W - 5 : INK_W;
        ink_glyph(canvas, 3, y + 1, glyph);
        draw_label(canvas, 16, y + 9, width - 20, frame->labels[row], false);
        if(row == selected) ink_focus(canvas, 0, y, width, INK_ROW_H);
    }

    if(frame->entry_count) {
        ink_scrollbar(canvas, &frame->list, frame->entry_count, LIST_ROWS);
    } else {
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(
            canvas,
            64,
            32,
            AlignCenter,
            AlignCenter,
            frame->creating ? "No folders inside" : "Empty folder");
    }

    const char* ok = frame->creating                         ? "Select" :
                     frame->entry_count && !frame->is_folder ? "Open" :
                                                               NULL;
    ink_keys(canvas, frame->is_root ? NULL : "Up", ok, frame->is_folder ? "Enter" : NULL);
}

// ****************
// Остальные экраны
// ****************
static void draw_start(Canvas* canvas) {
    ink_header(canvas, "Text processor", FAP_VERSION);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 2, 24, "View and edit any file");
    canvas_draw_str(canvas, 2, 34, "as text or HEX");
    canvas_draw_str(canvas, 2, 47, "(c) 2024-2026 Fortunate");
    ink_keys(canvas, "Help", "Open", "New");
}

static void draw_help(Canvas* canvas) {
    static const char* const lines[] = {
        "OK: edit, then type",
        "Hold OK: text / HEX, capital",
        "DEL: after cursor, hold: before",
        "Back: return, save changes",
        "Hold Back: exit",
    };
    ink_header(canvas, "Help", NULL);
    canvas_set_font(canvas, FontSecondary);
    for(uint8_t i = 0; i < COUNT_OF(lines); i++) {
        canvas_draw_str(canvas, 2, 23 + i * 9, lines[i]);
    }
}

void screens_draw(Canvas* canvas, const Frame* frame) {
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    switch(frame->mode) {
    case START:
        draw_start(canvas);
        break;
    case INSTRUCTION:
        draw_help(canvas);
        break;
    case LOADING:
        draw_path_header(canvas, frame);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 14, 32, "Loading...");
        ink_busy(canvas, 14, 38, 100, frame->busy_phase);
        break;
    case SAVING:
        // Запись идёт без остановок, поэтому полосы нет: она бы стояла на месте
        draw_file_header(canvas, frame);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 14, 32, "Saving...");
        break;
    case BROWSING:
        draw_list(canvas, frame);
        break;
    case NAMING:
        ink_header(canvas, "New file name", NULL);
        draw_text(canvas, frame);
        draw_keyboard(canvas, frame);
        break;
    case VIEWING:
    case EDITING:
    case TYPING:
        draw_file(canvas, frame);
        break;
    }
}
