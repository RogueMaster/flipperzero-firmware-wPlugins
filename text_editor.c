// *********************************
// Подключаем библиотеки и структуры
// *********************************
#include "text_editor.h"
#include "keyboard.h"
#include "font_cyrillic.h"

#include <toolbox/path.h>
#include <text_editor_icons.h>

#define ROW_HEIGHT 9
#define CHAR_WIDTH 6
#define CHAR_OTHER 0x7F // Метка символа, которого нет в шрифте
#define SCROLL_STEP 16u

#define KEYBOARD_Y 37
#define KEYBOARD_CELL_WIDTH 8

#ifndef FAP_VERSION
#define FAP_VERSION "2.2"
#endif

// *****************
// Функции отрисовки
// *****************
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

static void draw_header(Canvas* canvas, const Frame* frame) {
    const bool edit = frame->mode != VIEWING;
    canvas_set_font(canvas, FontKeyboard);
    // При правке заголовок тёмный, чтобы режимы не путались
    if(edit) {
        canvas_draw_box(canvas, 0, 0, 128, ROW_HEIGHT);
        canvas_set_color(canvas, ColorWhite);
    } else {
        canvas_draw_line(canvas, 0, ROW_HEIGHT - 1, 127, ROW_HEIGHT - 1);
    }

    const bool naming = frame->mode == NAMING;
    for(uint8_t i = 0; !naming && frame->name[i]; i++) {
        draw_symbol(canvas, 1 + i * CHAR_WIDTH, 7, frame->name[i]);
    }

    char info[12];
    const char* kind = frame->hex ? "HEX" : "TXT";
    if(naming) {
        canvas_draw_str(canvas, 1, 7, "New file name:");
        info[0] = '\0';
    } else if(edit) {
        snprintf(info, sizeof(info), "%sEDIT %s", frame->modified ? "*" : "", kind);
    } else {
        snprintf(info, sizeof(info), "%s %u%%", kind, frame->percent);
    }
    canvas_draw_str(canvas, 127 - (int32_t)strlen(info) * CHAR_WIDTH, 7, info);
    canvas_set_color(canvas, ColorBlack);
}

static void draw_text(Canvas* canvas, const Frame* frame) {
    for(uint8_t row = 0; row < frame->row_count; row++) {
        const int32_t y = ROW_HEIGHT * (row + 1);
        for(uint8_t column = 0; frame->text[row][column]; column++) {
            const uint16_t symbol = frame->text[row][column];
            const int32_t x = 1 + column * CHAR_WIDTH;
            draw_symbol(canvas, x, y + 8, symbol);
        }
    }

    if(frame->mode != VIEWING) {
        // Курсор стоит между символами
        const int32_t x = frame->cursor_column * CHAR_WIDTH;
        const int32_t y = ROW_HEIGHT * (frame->cursor_row + 1);
        canvas_draw_line(canvas, x, y, x, y + 8);
        canvas_draw_line(canvas, MAX(x - 1, 0), y, x + 1, y);
        canvas_draw_line(canvas, MAX(x - 1, 0), y + 8, x + 1, y + 8);
    }
}

static void draw_hex(Canvas* canvas, const Frame* frame) {
    char text[12];
    for(uint8_t row = 0; row < frame->row_count; row++) {
        const int32_t y = ROW_HEIGHT * (row + 2) - 1;
        snprintf(text, sizeof(text), "%06lX", (unsigned long)(frame->offset + row * HEX_COLUMNS));
        canvas_draw_str(canvas, 0, y, text + (strlen(text) - 6));

        for(uint8_t column = 0; column < HEX_COLUMNS; column++) {
            const uint8_t index = row * HEX_COLUMNS + column;
            const int32_t x = 40 + column * 14;
            const bool exists = index < frame->byte_count;
            const bool selected = frame->mode != VIEWING && row == frame->cursor_row &&
                                  column == frame->cursor_column;
            if(!exists && !selected) break;

            const uint8_t byte = frame->bytes[row][column];
            if(exists) {
                snprintf(text, sizeof(text), "%02X", byte);
            } else {
                // Место для нового байта в конце файла
                strlcpy(text, "++", sizeof(text));
            }

            if(selected) {
                if(frame->mode == TYPING) {
                    // Выделена только та цифра, которая меняется
                    canvas_draw_box(canvas, x - 1 + frame->nibble * CHAR_WIDTH, y - 7, 7, 9);
                    canvas_set_color(canvas, frame->nibble == 0 ? ColorWhite : ColorBlack);
                    canvas_draw_glyph(canvas, x, y, text[0]);
                    canvas_set_color(canvas, frame->nibble == 1 ? ColorWhite : ColorBlack);
                    canvas_draw_glyph(canvas, x + CHAR_WIDTH, y, text[1]);
                } else {
                    canvas_draw_box(canvas, x - 1, y - 7, 13, 9);
                    canvas_set_color(canvas, ColorWhite);
                    canvas_draw_str(canvas, x, y, text);
                }
                canvas_set_color(canvas, ColorBlack);
            } else {
                canvas_draw_str(canvas, x, y, text);
            }

            if(exists) {
                const bool printable = byte >= 0x20 && byte < 0x7F;
                canvas_draw_glyph(
                    canvas, 98 + column * CHAR_WIDTH, y, printable ? (char)byte : '.');
            }
        }
    }
}

static void draw_keyboard(Canvas* canvas, const Frame* frame) {
    canvas_draw_line(canvas, 0, KEYBOARD_Y - 1, 127, KEYBOARD_Y - 1);
    for(uint8_t row = 0; row < KEYBOARD_ROWS; row++) {
        const int32_t y = KEYBOARD_Y + ROW_HEIGHT * row;
        for(uint8_t column = 0; column < KEYBOARD_COLUMNS; column++) {
            const int32_t x = 1 + column * KEYBOARD_CELL_WIDTH;
            const bool func = column == KEYBOARD_COLUMN_FUNC;
            if(row == frame->key_row && column == frame->key_column) {
                canvas_draw_box(
                    canvas, func ? x + 7 : x - 1, y, func ? 20 : KEYBOARD_CELL_WIDTH, ROW_HEIGHT);
                canvas_set_color(canvas, ColorWhite);
            }
            if(func) {
                const char* label = row == KeyboardRowPage ? keyboard_next_page[frame->key_page] :
                                    row == KeyboardRowDelete ? "DEL" :
                                    frame->mode == NAMING    ? "OK" :
                                                               "RET";
                canvas_draw_str(canvas, x + 8, y + 7, label);
            } else {
                const char symbol = keyboard_pages[frame->key_page][row][column];
                if(symbol == ' ') {
                    // Пробел рисуем скобкой, иначе кнопки не видно
                    canvas_draw_line(canvas, x, y + 6, x + 5, y + 6);
                    canvas_draw_line(canvas, x, y + 4, x, y + 6);
                    canvas_draw_line(canvas, x + 5, y + 4, x + 5, y + 6);
                } else {
                    canvas_draw_glyph(canvas, x, y + 7, symbol);
                }
            }
            canvas_set_color(canvas, ColorBlack);
        }
    }
}

static void text_editor_app_draw_callback(Canvas* canvas, void* ctx) {
    furi_assert(ctx);
    TextEditorApp* app = ctx;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    const Frame* frame = &app->frame;

    // Очищаем холст
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    switch(frame->mode) {
    case START:
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(
            canvas, 64, 6, AlignCenter, AlignCenter, "Text Editor " FAP_VERSION);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(
            canvas, 64, 19, AlignCenter, AlignCenter, "View and edit any file");
        canvas_draw_str_aligned(canvas, 64, 29, AlignCenter, AlignCenter, "as text or HEX");
        canvas_draw_str_aligned(
            canvas, 64, 43, AlignCenter, AlignCenter, "(c) 2024-2026 Fortunate");
        elements_button_left(canvas, "Help");
        elements_button_center(canvas, "Open");
        elements_button_right(canvas, "New");
        break;

    case INSTRUCTION:
        canvas_set_font(canvas, FontSecondary);
        elements_multiline_text_aligned(
            canvas,
            2,
            1,
            AlignLeft,
            AlignTop,
            "OK: edit, then type\n"
            "Hold OK: text / HEX, capital\n"
            "DEL: after cursor\n"
            "Hold DEL: before cursor\n"
            "Back: return, save changes\n"
            "Hold Back: exit");
        break;

    case NAMING:
        draw_header(canvas, frame);
        draw_text(canvas, frame);
        draw_keyboard(canvas, frame);
        break;

    case SAVING:
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 32, AlignCenter, AlignCenter, "Saving...");
        break;

    case VIEWING:
    case EDITING:
    case TYPING:
        draw_header(canvas, frame);
        if(frame->hex) {
            draw_hex(canvas, frame);
        } else {
            draw_text(canvas, frame);
        }
        if(frame->mode == TYPING && !frame->hex) {
            draw_keyboard(canvas, frame);
        } else {
            elements_scrollbar_pos(
                canvas,
                128,
                ROW_HEIGHT + 1,
                64 - ROW_HEIGHT - 1,
                frame->percent * (SCROLL_STEP - 1) / 100,
                SCROLL_STEP);
        }
        break;
    }

    furi_mutex_release(app->mutex);
}

// ***********************************
// Функция обработки очереди сообщений
// ***********************************
static void text_editor_app_input_callback(InputEvent* event, void* ctx) {
    furi_assert(ctx);
    TextEditorApp* app = ctx;

    // Стрелки срабатывают сразу при нажатии, OK и Back различают короткое и долгое
    const bool arrow = event->key != InputKeyOk && event->key != InputKeyBack;
    const bool wanted = event->type == InputTypeRepeat ||
                        (arrow ? event->type == InputTypePress :
                                 (event->type == InputTypeShort || event->type == InputTypeLong));

    // Не ждём, если очередь полна: здесь работает поток GUI, его нельзя задерживать
    if(wanted) furi_message_queue_put(app->event_queue, event, 0);
}

// *****************
// Положение на экране
// *****************
static uint8_t visible_rows(const TextEditorApp* app) {
    return app->mode == TYPING && !app->hex ? TEXT_ROWS_TYPING : TEXT_ROWS;
}

// Сколько строк от top до конца документа, но не больше limit
static uint8_t count_rows(TextEditorApp* app, uint8_t limit) {
    if(app->hex) {
        const uint32_t rows =
            document_size(app->document) / HEX_COLUMNS + 1 - app->top / HEX_COLUMNS;
        return MIN(rows, (uint32_t)limit);
    }
    uint32_t start = app->top;
    uint8_t count = 1;
    while(count < limit) {
        const LayoutRow row = layout_row(app->document, start);
        if(row.end >= document_size(app->document) && !row.newline) break;
        start = row.end;
        count++;
    }
    return count;
}

static uint32_t row_before(TextEditorApp* app, uint32_t start) {
    if(app->hex) return start >= HEX_COLUMNS ? start - HEX_COLUMNS : 0;
    return layout_row_before(app->document, start);
}

static uint32_t row_after(TextEditorApp* app, uint32_t start) {
    return app->hex ? start + HEX_COLUMNS : layout_row(app->document, start).end;
}

// Поставить top на начало строки и не показывать пустоту после конца файла
static void fix_top(TextEditorApp* app) {
    const uint32_t size = document_size(app->document);
    app->top = MIN(app->top, size);
    if(app->hex) {
        app->top -= app->top % HEX_COLUMNS;
    } else {
        app->top = layout_row_start(app->document, app->top);
    }
    const uint8_t rows = visible_rows(app);
    while(app->top && count_rows(app, rows) < rows) {
        app->top = row_before(app, app->top);
    }
}

// Найти строку экрана с курсором. false - курсор ниже экрана
static bool find_cursor_row(TextEditorApp* app, uint8_t* index, uint32_t* start) {
    const uint32_t size = document_size(app->document);
    uint32_t row_start = app->top;
    for(uint8_t i = 0; i < visible_rows(app); i++) {
        const LayoutRow row = layout_row(app->document, row_start);
        if(app->cursor < row.end || (row.end >= size && !row.newline)) {
            *index = i;
            *start = row_start;
            return true;
        }
        row_start = row.end;
    }
    return false;
}

static void show_cursor(TextEditorApp* app) {
    if(app->hex) {
        const uint32_t row = app->cursor - app->cursor % HEX_COLUMNS;
        const uint32_t span = (TEXT_ROWS - 1) * HEX_COLUMNS;
        if(row < app->top) app->top = row;
        if(row > app->top + span) app->top = row - span;
        return;
    }
    uint8_t index;
    uint32_t start;
    while(app->cursor < app->top) {
        app->top = layout_row_before(app->document, app->top);
    }
    while(!find_cursor_row(app, &index, &start)) {
        app->top = layout_row(app->document, app->top).end;
    }
}

// После правки начало экрана могло перестать быть началом строки
static void show_edited(TextEditorApp* app) {
    app->top = app->hex ? app->top : layout_row_start(app->document, app->top);
    show_cursor(app);
}

// ********************************
// Подготовка содержимого экрана
// ********************************
// Перевести UTF-8 в коды для экрана, не больше limit символов
static void decode_text(const char* text, uint16_t* out, uint8_t limit) {
    uint8_t length = 0;
    while(*text && length < limit) {
        const uint8_t lead = *text++;
        uint16_t symbol = lead;
        if(lead >= 0x80) {
            symbol = CHAR_OTHER;
            if((lead & 0xE0) == 0xC0 && (*text & 0xC0) == 0x80) {
                const uint16_t code = (lead & 0x1F) << 6 | (*text & 0x3F);
                if(font_cyrillic_has(code)) symbol = code;
            }
            // Остальные байты этого же символа
            while((*text & 0xC0) == 0x80) text++;
        }
        out[length++] = symbol;
    }
    out[length] = 0;
    if(*text) out[length - 1] = '~'; // Не поместилось
}

static void fill_text(TextEditorApp* app, Frame* frame) {
    Document* doc = app->document;
    uint32_t start = app->top;
    for(uint8_t i = 0; i < frame->row_count; i++) {
        const LayoutRow row = layout_row(doc, start);
        uint8_t column = 0;
        for(uint32_t pos = start; pos < row.end;) {
            const LayoutChar ch = layout_char_at(doc, pos);
            const uint8_t width = layout_char_width(ch, column);
            const uint16_t symbol = ch.type == LayoutCharText ? ch.symbol :
                                    ch.type == LayoutCharTab  ? ' ' :
                                                                CHAR_OTHER;
            for(uint8_t n = 0; n < width && column < LAYOUT_COLUMNS; n++) {
                frame->text[i][column++] = symbol;
            }
            pos += ch.size;
        }
        frame->text[i][column] = 0;
        start = row.end;
    }

    uint32_t row_start;
    if(frame->mode != VIEWING && find_cursor_row(app, &frame->cursor_row, &row_start)) {
        frame->cursor_column = layout_column(doc, row_start, app->cursor);
    }
}

static void fill_hex(TextEditorApp* app, Frame* frame) {
    frame->offset = app->top;
    frame->byte_count =
        MIN(document_size(app->document) - app->top, (uint32_t)(TEXT_ROWS * HEX_COLUMNS));
    for(uint8_t i = 0; i < frame->byte_count; i++) {
        frame->bytes[i / HEX_COLUMNS][i % HEX_COLUMNS] = document_get(app->document, app->top + i);
    }
    frame->cursor_row = (app->cursor - app->top) / HEX_COLUMNS;
    frame->cursor_column = (app->cursor - app->top) % HEX_COLUMNS;
    frame->nibble = app->nibble;
}

static void fill_naming(TextEditorApp* app, Frame* frame) {
    frame->hex = false;
    frame->row_count = 2;
    decode_text(furi_string_get_cstr(app->folder), frame->text[0], LAYOUT_COLUMNS);

    // Длинное имя сдвигаем, чтобы курсор оставался на экране
    const uint8_t shift = app->name_cursor > LAYOUT_COLUMNS ? app->name_cursor - LAYOUT_COLUMNS :
                                                              0;
    decode_text(app->file_name + shift, frame->text[1], LAYOUT_COLUMNS);
    frame->cursor_row = 1;
    frame->cursor_column = app->name_cursor - shift;
}

static void update_screen(TextEditorApp* app) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    Frame* frame = &app->frame;
    frame->mode = app->mode;
    frame->key_page = app->key_page;
    frame->key_row = app->key_row;
    frame->key_column = app->key_column;
    if(app->mode == NAMING) fill_naming(app, frame);
    if(app->mode == VIEWING || app->mode == EDITING || app->mode == TYPING) {
        const uint32_t size = document_size(app->document);
        const uint8_t rows = visible_rows(app);
        const uint8_t left = count_rows(app, rows + 1);
        frame->hex = app->hex;
        frame->modified = document_is_modified(app->document);
        frame->row_count = MIN(left, rows);
        // Последняя строка на экране - значит, досмотрели до конца
        frame->percent = left <= rows ? 100 : (uint64_t)app->top * 100 / size;
        if(app->hex) {
            fill_hex(app, frame);
        } else {
            fill_text(app, frame);
        }
    }
    furi_mutex_release(app->mutex);

    // Вызывать только после освобождения mutex, иначе возможна взаимная блокировка с GUI
    view_port_update(app->view_port);
}

// *********
// Сообщения
// *********
static void show_message(TextEditorApp* app, const char* header, const char* text) {
    DialogMessage* message = dialog_message_alloc();
    dialog_message_set_header(message, header, 64, 4, AlignCenter, AlignTop);
    dialog_message_set_text(message, text, 64, 32, AlignCenter, AlignCenter);
    dialog_message_set_buttons(message, NULL, "OK", NULL);
    dialog_message_show(app->dialogs, message);
    dialog_message_free(message);
}

static void show_status(TextEditorApp* app, DocumentStatus status) {
    switch(status) {
    case DocumentOk:
        break;
    case DocumentErrorOpen:
        show_message(app, "Error", "Can't open the file");
        break;
    case DocumentErrorTooBig:
        show_message(app, "Error", "The file is over 2 GB");
        break;
    case DocumentErrorRead:
        show_message(app, "Error", "Can't read the file.\nCheck the SD card");
        break;
    case DocumentErrorWrite:
        show_message(app, "Not saved", "Write error.\nCheck the SD card");
        break;
    case DocumentErrorSpace:
        show_message(app, "Not saved", "Not enough space\non the SD card");
        break;
    case DocumentErrorReplace:
        show_message(app, "Saved to a copy", "Can't replace the file,\nsee .tmp file next to it");
        break;
    }
}

static void show_memory_error(TextEditorApp* app) {
    show_message(app, "Too many changes", "Memory limit reached.\nSave the file and go on");
}

// *********************
// Открытие и сохранение
// *********************
static void update_name(TextEditorApp* app) {
    FuriString* name = furi_string_alloc();
    path_extract_basename(document_get_path(app->document), name);
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    decode_text(furi_string_get_cstr(name), app->frame.name, NAME_LENGTH);
    furi_mutex_release(app->mutex);
    furi_string_free(name);
}

// Новые строки добавляем с тем же окончанием, что уже есть в файле
static bool detect_crlf(Document* doc) {
    const uint32_t limit = MIN(document_size(doc), 1024u);
    for(uint32_t pos = 1; pos < limit; pos++) {
        if(document_get(doc, pos) == '\n') return document_get(doc, pos - 1) == '\r';
    }
    return false;
}

static bool open_file(TextEditorApp* app, const char* path) {
    const DocumentStatus status = document_open(app->document, path);
    if(status != DocumentOk) {
        show_status(app, status);
        return false;
    }
    app->top = 0;
    app->cursor = 0;
    app->hex = false;
    app->created = false;
    app->crlf = detect_crlf(app->document);
    app->mode = VIEWING;
    path_extract_dirname(path, app->folder);
    update_name(app);
    return true;
}

// Предложить выбрать файл. Отказ возвращает на стартовый экран
static void choose_file(TextEditorApp* app) {
    app->mode = START;
    document_close(app->document);
    update_screen(app);

    DialogsFileBrowserOptions options;
    dialog_file_browser_set_basic_options(&options, "*", &I_text_editor_10px);
    options.base_path = STORAGE_EXT_PATH_PREFIX;
    options.hide_ext = false;
    options.skip_assets = false;

    while(dialog_file_browser_show(app->dialogs, app->path, app->path, &options)) {
        if(open_file(app, furi_string_get_cstr(app->path))) break;
    }
}

// Закончить правку. false - пользователь решил продолжить или запись не удалась
static bool finish_editing(TextEditorApp* app) {
    if(document_is_modified(app->document)) {
        DialogMessage* message = dialog_message_alloc();
        dialog_message_set_header(message, "Save changes?", 64, 4, AlignCenter, AlignTop);
        dialog_message_set_text(
            message, "Back - continue editing", 64, 32, AlignCenter, AlignCenter);
        dialog_message_set_buttons(message, "Discard", NULL, "Save");
        const DialogMessageButton button = dialog_message_show(app->dialogs, message);
        dialog_message_free(message);

        if(button == DialogMessageButtonLeft) {
            document_revert(app->document);
            if(app->created) {
                // От нового файла отказались - не оставляем на карте пустой
                app->created = false;
                document_close(app->document);
                storage_common_remove(app->storage, document_get_path(app->document));
                furi_string_set(app->path, STORAGE_EXT_PATH_PREFIX);
                app->mode = START;
                return true;
            }
        } else if(button == DialogMessageButtonRight) {
            const DrawMode mode = app->mode;
            app->mode = SAVING;
            update_screen(app);
            const DocumentStatus status = document_save(app->document);
            app->mode = mode;
            update_name(app);
            show_status(app, status);
            if(status != DocumentOk && status != DocumentErrorReplace) return false;
            app->created = false;
        } else {
            return false;
        }
    }
    app->mode = VIEWING;
    fix_top(app);
    return true;
}

// ***************
// Режим просмотра
// ***************

// Чем дольше удерживают кнопку, тем крупнее шаг: большой файл иначе не пролистать
static uint32_t page_multiplier(const TextEditorApp* app) {
    if(app->repeat_count < 8) return 1;
    if(app->repeat_count < 20) return 8;
    if(app->repeat_count < 40) return 64;
    return 1024;
}

static void scroll_page(TextEditorApp* app, bool down) {
    const uint32_t size = document_size(app->document);
    const uint32_t multiplier = page_multiplier(app);
    if(multiplier > 1) {
        const uint32_t step = multiplier * TEXT_ROWS * (app->hex ? HEX_COLUMNS : LAYOUT_COLUMNS);
        if(down) {
            app->top = size - app->top > step ? app->top + step : size;
        } else {
            app->top = app->top > step ? app->top - step : 0;
        }
    } else {
        for(uint8_t i = 0; i < TEXT_ROWS; i++) {
            if(!down) {
                app->top = row_before(app, app->top);
            } else if(count_rows(app, TEXT_ROWS + 1) > TEXT_ROWS) {
                app->top = row_after(app, app->top);
            }
        }
    }
    fix_top(app);
}

static void toggle_hex(TextEditorApp* app) {
    app->hex = !app->hex;
    if(!app->hex) app->cursor = layout_align(app->document, app->cursor);
    fix_top(app);
    if(app->mode == EDITING) show_cursor(app);
}

static void start_editing(TextEditorApp* app) {
    // После отказа от правок файл мог стать короче
    app->cursor = MIN(app->cursor, document_size(app->document));
    // Курсор остаётся на прежнем месте, если оно на экране
    uint32_t end = app->top;
    for(uint8_t i = count_rows(app, TEXT_ROWS); i > 0; i--) {
        end = row_after(app, end);
    }
    if(app->cursor < app->top || app->cursor >= end) app->cursor = app->top;
    if(!app->hex) app->cursor = layout_align(app->document, app->cursor);
    app->mode = EDITING;
    show_cursor(app);
}

static void input_viewing(TextEditorApp* app, const InputEvent* event) {
    switch(event->key) {
    case InputKeyUp:
        app->top = row_before(app, app->top);
        break;
    case InputKeyDown:
        if(count_rows(app, TEXT_ROWS + 1) > TEXT_ROWS) app->top = row_after(app, app->top);
        break;
    case InputKeyLeft:
        scroll_page(app, false);
        break;
    case InputKeyRight:
        scroll_page(app, true);
        break;
    case InputKeyOk:
        if(event->type == InputTypeShort) start_editing(app);
        if(event->type == InputTypeLong) toggle_hex(app);
        break;
    case InputKeyBack:
        if(event->type == InputTypeShort) choose_file(app);
        break;
    default:
        break;
    }
}

// ****************************
// Режим правки: выбор места
// ****************************
static void move_cursor(TextEditorApp* app, InputKey key) {
    Document* doc = app->document;
    const uint32_t size = document_size(doc);

    if(key == InputKeyLeft) {
        if(app->hex) {
            if(app->cursor) app->cursor--;
        } else {
            app->cursor = layout_char_before(doc, app->cursor);
        }
    } else if(key == InputKeyRight) {
        if(app->cursor < size) {
            app->cursor += app->hex ? 1 : layout_char_at(doc, app->cursor).size;
        }
    } else if(app->hex) {
        if(key == InputKeyUp && app->cursor >= HEX_COLUMNS) app->cursor -= HEX_COLUMNS;
        if(key == InputKeyDown) app->cursor = MIN(app->cursor + HEX_COLUMNS, size);
    } else {
        uint8_t index;
        uint32_t start;
        if(find_cursor_row(app, &index, &start)) {
            const uint8_t column = layout_column(doc, start, app->cursor);
            if(key == InputKeyUp && start > 0) {
                app->cursor = layout_position(doc, layout_row_before(doc, start), column);
            } else if(key == InputKeyDown) {
                const LayoutRow row = layout_row(doc, start);
                if(row.end < size || row.newline) {
                    app->cursor = layout_position(doc, row.end, column);
                }
            }
        }
    }
    show_cursor(app);
}

static void start_typing(TextEditorApp* app) {
    if(app->hex) {
        // За последним байтом - добавляем новый
        if(app->cursor == document_size(app->document)) {
            const uint8_t zero = 0;
            if(!document_insert(app->document, app->cursor, &zero, 1)) {
                show_memory_error(app);
                return;
            }
        }
        app->nibble = 0;
    }
    app->mode = TYPING;
    show_cursor(app);
}

static void input_editing(TextEditorApp* app, const InputEvent* event) {
    if(event->key == InputKeyOk) {
        if(event->type == InputTypeShort) start_typing(app);
        if(event->type == InputTypeLong) toggle_hex(app);
    } else if(event->key == InputKeyBack) {
        if(event->type == InputTypeShort) finish_editing(app);
    } else {
        move_cursor(app, event->key);
    }
}

// ***********
// Новый файл
// ***********
static void start_naming(TextEditorApp* app) {
    // Курсор стоит перед расширением: остаётся набрать имя
    strlcpy(app->file_name, ".txt", sizeof(app->file_name));
    app->name_cursor = 0;
    app->key_page = 0;
    app->key_row = 0;
    app->key_column = 0;
    app->mode = NAMING;
}

static void type_name(TextEditorApp* app, char symbol) {
    const size_t length = strlen(app->file_name);
    if(length + 1 >= sizeof(app->file_name)) return;
    char* place = app->file_name + app->name_cursor;
    memmove(place + 1, place, length - app->name_cursor + 1);
    *place = symbol;
    app->name_cursor++;
}

static void delete_name_symbol(TextEditorApp* app, bool before) {
    if(before) {
        if(app->name_cursor == 0) return;
        app->name_cursor--;
    }
    char* place = app->file_name + app->name_cursor;
    if(*place) memmove(place, place + 1, strlen(place));
}

static void create_file(TextEditorApp* app) {
    const char* name = app->file_name;
    const size_t length = strlen(name);
    if(app->name_cursor == 0) {
        show_message(app, "New file", "Enter a file name");
        return;
    }
    // Эти знаки в именах на SD-карте запрещены, а точка или пробел в конце теряются
    bool valid = name[length - 1] != '.' && name[length - 1] != ' ';
    for(size_t i = 0; i < length; i++) {
        if(strchr("\\/:*?\"<>|", name[i])) valid = false;
    }
    if(!valid) {
        show_message(
            app, "Wrong name", "Don't use \\ / : * ? \" < > |\nor a dot, space at the end");
        return;
    }

    FuriString* path = furi_string_alloc();
    furi_string_printf(path, "%s/%s", furi_string_get_cstr(app->folder), name);
    if(storage_common_exists(app->storage, furi_string_get_cstr(path))) {
        show_message(app, "Already exists", "Enter another name");
    } else {
        File* file = storage_file_alloc(app->storage);
        bool ok = storage_file_open(file, furi_string_get_cstr(path), FSAM_WRITE, FSOM_CREATE_NEW);
        ok = storage_file_close(file) && ok;
        storage_file_free(file);
        if(!ok) {
            show_message(app, "Error", "Can't create the file.\nCheck the SD card");
        } else if(open_file(app, furi_string_get_cstr(path))) {
            // Сразу можно печатать
            furi_string_set(app->path, furi_string_get_cstr(path));
            app->created = true;
            app->mode = TYPING;
            app->key_row = 0;
            app->key_column = 0;
        }
    }
    furi_string_free(path);
}

// *******************
// Режим правки: ввод
// *******************
static void type_bytes(TextEditorApp* app, const char* data, uint8_t size) {
    if(app->mode == NAMING) {
        type_name(app, data[0]);
        return;
    }
    if(document_insert(app->document, app->cursor, (const uint8_t*)data, size)) {
        app->cursor += size;
        show_edited(app);
    } else {
        show_memory_error(app);
    }
}

static void delete_symbol(TextEditorApp* app, bool before) {
    if(app->mode == NAMING) {
        delete_name_symbol(app, before);
        return;
    }
    uint32_t start = app->cursor;
    uint32_t end = start;
    if(before) {
        start = layout_char_before(app->document, end);
    } else if(end < document_size(app->document)) {
        end += layout_char_at(app->document, end).size;
    }
    if(document_delete(app->document, start, end - start)) {
        app->cursor = start;
        show_edited(app);
    } else {
        show_memory_error(app);
    }
}

static void press_key(TextEditorApp* app, InputType type) {
    if(app->key_column == KEYBOARD_COLUMN_FUNC) {
        // Удержание повторяет только удаление
        if(app->key_row == KeyboardRowDelete) {
            // Нажатие удаляет символ после курсора, удержание - символы перед ним
            delete_symbol(app, type != InputTypeShort);
        } else if(type == InputTypeRepeat) {
            return;
        } else if(app->key_row == KeyboardRowPage) {
            app->key_page = (app->key_page + 1) % KEYBOARD_PAGES;
        } else if(app->mode == NAMING) {
            create_file(app);
        } else if(app->crlf) {
            type_bytes(app, "\r\n", 2);
        } else {
            type_bytes(app, "\n", 1);
        }
        return;
    }
    if(type == InputTypeRepeat) return;

    char symbol = keyboard_pages[app->key_page][app->key_row][app->key_column];
    const bool letter = symbol >= 'a' && symbol <= 'z';
    // Удержание - заглавная буква
    if(type == InputTypeLong && letter) symbol -= 0x20;
    type_bytes(app, &symbol, 1);
}

static void input_keyboard(TextEditorApp* app, const InputEvent* event) {
    switch(event->key) {
    case InputKeyUp:
        app->key_row = (app->key_row + KEYBOARD_ROWS - 1) % KEYBOARD_ROWS;
        break;
    case InputKeyDown:
        app->key_row = (app->key_row + 1) % KEYBOARD_ROWS;
        break;
    case InputKeyLeft:
        app->key_column = (app->key_column + KEYBOARD_COLUMNS - 1) % KEYBOARD_COLUMNS;
        break;
    case InputKeyRight:
        app->key_column = (app->key_column + 1) % KEYBOARD_COLUMNS;
        break;
    case InputKeyOk:
        press_key(app, event->type);
        break;
    default:
        break;
    }
}

static void change_nibble(TextEditorApp* app, bool up) {
    const uint8_t shift = app->nibble ? 0 : 4;
    const uint8_t byte = document_get(app->document, app->cursor);
    const uint8_t digit = ((byte >> shift) + (up ? 1 : 15)) & 0x0F;
    const uint8_t value = (byte & ~(0x0F << shift)) | (digit << shift);
    if(!document_overwrite(app->document, app->cursor, value)) show_memory_error(app);
}

static void input_nibble(TextEditorApp* app, const InputEvent* event) {
    switch(event->key) {
    case InputKeyUp:
    case InputKeyDown:
        change_nibble(app, event->key == InputKeyUp);
        break;
    case InputKeyLeft:
        if(app->nibble) {
            app->nibble = 0;
        } else if(app->cursor) {
            app->cursor--;
            app->nibble = 1;
        }
        break;
    case InputKeyRight:
        if(!app->nibble) {
            app->nibble = 1;
        } else if(app->cursor + 1 < document_size(app->document)) {
            app->cursor++;
            app->nibble = 0;
        }
        break;
    case InputKeyOk:
        if(event->type == InputTypeShort) app->mode = EDITING;
        break;
    default:
        break;
    }
    show_cursor(app);
}

static void input_typing(TextEditorApp* app, const InputEvent* event) {
    if(event->key == InputKeyBack) {
        if(event->type == InputTypeShort) app->mode = EDITING;
    } else if(app->hex) {
        input_nibble(app, event);
    } else {
        input_keyboard(app, event);
    }
}

// ***********************
// Обработка нажатий кнопок
// ***********************
static void text_editor_app_input(TextEditorApp* app, const InputEvent* event) {
    if(event->type == InputTypeRepeat) {
        if(app->repeat_count < UINT16_MAX) app->repeat_count++;
    } else {
        app->repeat_count = 0;
    }

    // Зажали Назад - выход из программы. Несохранённые правки не теряем молча
    if(event->key == InputKeyBack && event->type == InputTypeLong) {
        if(finish_editing(app)) app->running = false;
        return;
    }

    switch(app->mode) {
    case START:
        if(event->type == InputTypeRepeat) break;
        if(event->key == InputKeyOk) choose_file(app);
        if(event->key == InputKeyLeft) app->mode = INSTRUCTION;
        if(event->key == InputKeyRight) start_naming(app);
        if(event->key == InputKeyBack) app->running = false;
        break;
    case NAMING:
        if(event->key == InputKeyBack) {
            app->mode = START;
        } else {
            input_keyboard(app, event);
        }
        break;
    case INSTRUCTION:
        if(event->key == InputKeyBack || event->key == InputKeyOk) app->mode = START;
        break;
    case VIEWING:
        input_viewing(app, event);
        break;
    case EDITING:
        input_editing(app, event);
        break;
    case TYPING:
        input_typing(app, event);
        break;
    case SAVING:
        break;
    }
}

// **************************
// Функция выделения ресурсов
// **************************
static TextEditorApp* text_editor_app_alloc(void) {
    TextEditorApp* app = malloc(sizeof(TextEditorApp));
    memset(app, 0, sizeof(TextEditorApp));
    app->mode = START;
    app->running = true;

    app->storage = furi_record_open(RECORD_STORAGE);
    app->dialogs = furi_record_open(RECORD_DIALOGS);
    app->path = furi_string_alloc_set(STORAGE_EXT_PATH_PREFIX);
    app->folder = furi_string_alloc_set(STORAGE_EXT_PATH_PREFIX);
    app->document = document_alloc(app->storage);

    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->event_queue = furi_message_queue_alloc(8, sizeof(InputEvent));

    // Подключаем обработчики
    app->view_port = view_port_alloc();
    view_port_draw_callback_set(app->view_port, text_editor_app_draw_callback, app);
    view_port_input_callback_set(app->view_port, text_editor_app_input_callback, app);

    app->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);
    return app;
}

// *****************************
// Функция освобождения ресурсов
// *****************************
static void text_editor_app_free(TextEditorApp* app) {
    furi_assert(app);

    // Сначала убираем порт просмотра: после этого обработчики больше не вызываются
    view_port_enabled_set(app->view_port, false);
    gui_remove_view_port(app->gui, app->view_port);
    view_port_free(app->view_port);
    furi_record_close(RECORD_GUI);

    furi_message_queue_free(app->event_queue);
    furi_mutex_free(app->mutex);

    document_free(app->document);
    furi_string_free(app->path);
    furi_string_free(app->folder);
    furi_record_close(RECORD_DIALOGS);
    furi_record_close(RECORD_STORAGE);

    free(app);
}

// ******************
// Основная программа
// ******************
int32_t text_editor_app(void* p) {
    // Выделяем ресурсы
    TextEditorApp* app = text_editor_app_alloc();

    // Файл могли передать при запуске, иначе показываем стартовый экран
    const char* path = p;
    if(path && path[0]) {
        furi_string_set(app->path, path);
        open_file(app, path);
    }

    InputEvent event;
    while(app->running) {
        update_screen(app);

        // Карту вынули или она не читается: показывать и сохранять уже нечего
        if(document_has_read_error(app->document)) {
            document_close(app->document);
            app->mode = START;
            show_status(app, DocumentErrorRead);
            continue;
        }

        if(furi_message_queue_get(app->event_queue, &event, FuriWaitForever) == FuriStatusOk) {
            text_editor_app_input(app, &event);
        }
    }

    // Освобождаем ресурсы
    text_editor_app_free(app);
    return 0;
}
