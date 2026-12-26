#pragma once

#include <furi.h>
#include <gui/gui.h>
#include <input/input.h>
#include <dialogs/dialogs.h>
#include <storage/storage.h>

#include "document.h"
#include "layout.h"
#include "screens.h"

#define FILE_NAME_SIZE 64u // Имя нового файла вместе с нулём в конце
#define LIST_MAX       2000u // Файлов и папок в списке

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
    InkList list; // Выбранная запись и первая на экране
    uint8_t busy_phase; // Движение полосы, пока читается папка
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
} TextProcessorApp;
