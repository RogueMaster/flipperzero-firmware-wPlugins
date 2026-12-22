#pragma once

#include <furi.h>
#include <gui/gui.h>
#include <gui/elements.h>
#include <input/input.h>
#include <dialogs/dialogs.h>
#include <storage/storage.h>

#include "document.h"
#include "layout.h"

#define TEXT_ROWS        6u // Строк на экране при просмотре и перемещении курсора
#define TEXT_ROWS_TYPING 3u // Столько же, когда снизу открыта клавиатура
#define HEX_COLUMNS      4u // Байт в строке HEX
#define FILE_NAME_SIZE   64u // Имя нового файла вместе с нулём в конце
#define LIST_ROWS        4u // Строк списка файлов на экране
#define LIST_MAX         2000u // Файлов и папок в списке
#define NAME_LENGTH      11u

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
    uint16_t name[NAME_LENGTH + 1]; // Коды Unicode
    uint8_t percent;

    uint8_t row_count;
    union {
        uint16_t text[TEXT_ROWS][LAYOUT_COLUMNS + 1]; // Коды Unicode
        uint8_t bytes[TEXT_ROWS][HEX_COLUMNS];
    };
    uint16_t path[LAYOUT_COLUMNS + 1]; // Открытая папка
    uint16_t entry_count;
    uint16_t entry_index;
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

// Структура программы
typedef struct {
    Gui* gui;
    ViewPort* view_port;
    FuriMessageQueue* event_queue;
    FuriMutex* mutex; // Защищает frame
    Frame frame;

    Storage* storage;
    DialogsApp* dialogs;
    FuriString* path;
    FuriString* folder; // Папка, открытая в списке
    bool creating; // Выбираем папку для нового файла, а не файл
    char** entries; // Содержимое папки: признак ENTRY_... и имя
    uint16_t entry_count;
    uint16_t entry_capacity;
    uint16_t entry_index;
    char file_name[FILE_NAME_SIZE];
    uint8_t name_cursor;
    bool created; // Файл только что создан и ещё ни разу не сохранён
    Document* document;

    DrawMode mode;
    bool hex;
    bool crlf; // В файле переводы строк Windows
    bool running;
    uint32_t top; // Первый байт на экране
    uint32_t cursor;
    uint8_t nibble; // 0 - старший полубайт, 1 - младший
    uint16_t repeat_count; // Сколько повторов подряд при удержании кнопки

    uint8_t key_page;
    uint8_t key_row;
    uint8_t key_column;
} TextEditorApp;
