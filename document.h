#pragma once

// Документ: файл на SD-карте + список правок в памяти.
//
// Файл целиком в память не загружается. Документ описан списком кусков: каждый кусок
// указывает либо на участок исходного файла, либо на буфер добавленных байт. С карты
// читаются только нужные страницы, поэтому размер файла на расход памяти не влияет.

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <storage/storage.h>

typedef struct Document Document;

typedef enum {
    DocumentOk,
    DocumentErrorOpen, // Файл не открылся
    DocumentErrorTooBig, // Больше 2 ГБ
    DocumentErrorRead, // Ошибка чтения
    DocumentErrorWrite, // Ошибка записи, исходный файл цел
    DocumentErrorSpace, // Мало места на карте
    DocumentErrorReplace, // Не удалось заменить исходный файл, правки остались во временном
} DocumentStatus;

Document* document_alloc(Storage* storage);
void document_free(Document* doc);

DocumentStatus document_open(Document* doc, const char* path);
void document_close(Document* doc);

// Записать правки в файл. При ошибке правки в памяти сохраняются
DocumentStatus document_save(Document* doc);

// Забыть все правки
void document_revert(Document* doc);

const char* document_get_path(const Document* doc);
uint32_t document_size(const Document* doc);
bool document_is_modified(const Document* doc);

// Была ли ошибка чтения с карты (например, карту вынули)
bool document_has_read_error(const Document* doc);

// Байт по смещению. За концом документа и при ошибке чтения - 0
uint8_t document_get(Document* doc, uint32_t pos);

// Возвращают false, если не хватило памяти под правки; документ при этом не меняется
bool document_insert(Document* doc, uint32_t pos, const uint8_t* data, uint32_t size);
bool document_delete(Document* doc, uint32_t pos, uint32_t size);
bool document_overwrite(Document* doc, uint32_t pos, uint8_t value);
