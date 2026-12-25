#include "document.h"

#include <furi.h>

#define TAG "TextProcessor"

// Кэш чтения: две страницы, чтобы проход через их границу не читал карту на каждом шаге
#define PAGE_SIZE  512u
#define PAGE_COUNT 2u
#define PAGE_NONE  UINT32_MAX

// Буфер добавленных байт выделяется блоками по мере надобности
#define ADD_BLOCK_SIZE 256u
#define ADD_BLOCK_MAX  32u // Не более 8 КБ нового текста между сохранениями

#define PIECES_STEP 32u
#define PIECES_MAX  512u // Не более 4 КБ на список кусков

// Сколько памяти всегда оставляем системе: нехватка памяти во Flipper - это перезагрузка
#define HEAP_RESERVE (8u * 1024u)

#define COPY_BUFFER_SIZE 512u
#define MAX_FILE_SIZE    0x7FFFFFFFu

typedef struct {
    uint32_t added : 1; // 1 - из буфера добавленных байт, 0 - из файла
    uint32_t offset : 31;
    uint32_t size;
} Piece;

typedef struct {
    uint32_t index; // Номер страницы файла или PAGE_NONE
    uint8_t data[PAGE_SIZE];
} Page;

struct Document {
    Storage* storage;
    File* file;
    FuriString* path;
    uint32_t file_size;

    Page pages[PAGE_COUNT];
    uint8_t last_page;
    bool read_error;

    Piece* pieces;
    uint16_t piece_count;
    uint16_t piece_capacity;
    uint32_t size;
    bool modified;

    // Последний найденный кусок: соседние байты обычно лежат в нём же
    uint16_t cur_piece;
    uint32_t cur_start;

    uint8_t* add_blocks[ADD_BLOCK_MAX];
    uint32_t add_size;
};

static bool memory_available(size_t size) {
    return memmgr_heap_get_max_free_block() >= size + HEAP_RESERVE;
}

// *******************
// Чтение файла с карты
// *******************
static void document_drop_pages(Document* doc) {
    for(size_t i = 0; i < PAGE_COUNT; i++) {
        doc->pages[i].index = PAGE_NONE;
    }
}

static uint8_t document_file_byte(Document* doc, uint32_t offset) {
    // После первой ошибки карту больше не дёргаем
    if(doc->read_error) return 0;

    const uint32_t index = offset / PAGE_SIZE;
    if(doc->pages[doc->last_page].index != index) {
        doc->last_page = (doc->last_page + 1) % PAGE_COUNT;
        Page* page = &doc->pages[doc->last_page];
        if(page->index != index) {
            const uint32_t start = index * PAGE_SIZE;
            const size_t want = MIN(PAGE_SIZE, doc->file_size - start);
            page->index = PAGE_NONE;
            if(!storage_file_seek(doc->file, start, true) ||
               storage_file_read(doc->file, page->data, want) != want) {
                doc->read_error = true;
                return 0;
            }
            page->index = index;
        }
    }
    return doc->pages[doc->last_page].data[offset % PAGE_SIZE];
}

static uint8_t* document_added_byte(Document* doc, uint32_t offset) {
    return &doc->add_blocks[offset / ADD_BLOCK_SIZE][offset % ADD_BLOCK_SIZE];
}

// *************
// Список кусков
// *************

// Найти кусок, в котором лежит pos. Для pos == size вернёт piece_count
static uint16_t document_find(Document* doc, uint32_t pos) {
    if(doc->cur_piece > doc->piece_count) {
        doc->cur_piece = 0;
        doc->cur_start = 0;
    }
    while(pos < doc->cur_start) {
        doc->cur_piece--;
        doc->cur_start -= doc->pieces[doc->cur_piece].size;
    }
    while(doc->cur_piece < doc->piece_count &&
          pos >= doc->cur_start + doc->pieces[doc->cur_piece].size) {
        doc->cur_start += doc->pieces[doc->cur_piece].size;
        doc->cur_piece++;
    }
    return doc->cur_piece;
}

static void document_reset_find(Document* doc) {
    doc->cur_piece = 0;
    doc->cur_start = 0;
}

static bool document_reserve_pieces(Document* doc, uint16_t extra) {
    const uint16_t need = doc->piece_count + extra;
    if(need <= doc->piece_capacity) return true;
    if(need > PIECES_MAX) return false;

    const uint16_t capacity = doc->piece_capacity + PIECES_STEP;
    if(!memory_available(capacity * sizeof(Piece))) return false;
    doc->pieces = realloc(doc->pieces, capacity * sizeof(Piece)); //-V701
    doc->piece_capacity = capacity;
    return true;
}

static bool document_reserve_added(Document* doc, uint32_t extra) {
    const uint32_t need = doc->add_size + extra;
    if(need > ADD_BLOCK_SIZE * ADD_BLOCK_MAX) return false;
    for(uint32_t i = 0; i * ADD_BLOCK_SIZE < need; i++) {
        if(doc->add_blocks[i]) continue;
        if(!memory_available(ADD_BLOCK_SIZE)) return false;
        doc->add_blocks[i] = malloc(ADD_BLOCK_SIZE);
    }
    return true;
}

static void document_insert_piece(Document* doc, uint16_t index, Piece piece) {
    memmove(
        &doc->pieces[index + 1], &doc->pieces[index], (doc->piece_count - index) * sizeof(Piece));
    doc->pieces[index] = piece;
    doc->piece_count++;
}

static void document_remove_piece(Document* doc, uint16_t index) {
    doc->piece_count--;
    memmove(
        &doc->pieces[index], &doc->pieces[index + 1], (doc->piece_count - index) * sizeof(Piece));
}

// Разрезать кусок так, чтобы с pos начинался отдельный кусок. Место уже зарезервировано
static uint16_t document_split(Document* doc, uint32_t pos) {
    const uint16_t index = document_find(doc, pos);
    const uint32_t head = pos - doc->cur_start;
    if(index == doc->piece_count || head == 0) return index;

    Piece tail = doc->pieces[index];
    tail.offset += head;
    tail.size -= head;
    doc->pieces[index].size = head;
    document_insert_piece(doc, index + 1, tail);
    return index + 1;
}

void document_revert(Document* doc) {
    furi_check(doc);
    for(size_t i = 0; i < ADD_BLOCK_MAX; i++) {
        free(doc->add_blocks[i]);
        doc->add_blocks[i] = NULL;
    }
    doc->add_size = 0;

    free(doc->pieces);
    doc->pieces = malloc(PIECES_STEP * sizeof(Piece));
    doc->piece_capacity = PIECES_STEP;
    doc->piece_count = 0;
    if(doc->file_size) {
        doc->pieces[0] = (Piece){.added = 0, .offset = 0, .size = doc->file_size};
        doc->piece_count = 1;
    }
    doc->size = doc->file_size;
    doc->modified = false;
    document_reset_find(doc);
}

// ********************
// Создание и открытие
// ********************
Document* document_alloc(Storage* storage) {
    Document* doc = malloc(sizeof(Document));
    memset(doc, 0, sizeof(Document));
    doc->storage = storage;
    doc->file = storage_file_alloc(storage);
    doc->path = furi_string_alloc();
    document_drop_pages(doc);
    document_revert(doc);
    return doc;
}

void document_free(Document* doc) {
    furi_check(doc);
    document_close(doc);
    free(doc->pieces);
    furi_string_free(doc->path);
    storage_file_free(doc->file);
    free(doc);
}

void document_close(Document* doc) {
    furi_check(doc);
    if(storage_file_is_open(doc->file)) storage_file_close(doc->file);
    doc->file_size = 0;
    doc->read_error = false;
    document_drop_pages(doc);
    document_revert(doc);
}

DocumentStatus document_open(Document* doc, const char* path) {
    furi_check(doc);
    document_close(doc);
    // При повторном открытии сюда приходит указатель на нашу же строку
    if(path != furi_string_get_cstr(doc->path)) furi_string_set(doc->path, path);

    if(!storage_file_open(
           doc->file, furi_string_get_cstr(doc->path), FSAM_READ, FSOM_OPEN_EXISTING)) {
        // После неудачного открытия файл всё равно нужно закрыть
        storage_file_close(doc->file);
        return DocumentErrorOpen;
    }

    const uint64_t size = storage_file_size(doc->file);
    if(size > MAX_FILE_SIZE) {
        document_close(doc);
        return DocumentErrorTooBig;
    }
    doc->file_size = size;
    document_revert(doc);
    return DocumentOk;
}

const char* document_get_path(const Document* doc) {
    return furi_string_get_cstr(doc->path);
}

uint32_t document_size(const Document* doc) {
    return doc->size;
}

bool document_is_modified(const Document* doc) {
    return doc->modified;
}

bool document_has_read_error(const Document* doc) {
    return doc->read_error;
}

// ******
// Правка
// ******
uint8_t document_get(Document* doc, uint32_t pos) {
    if(pos >= doc->size) return 0;
    const Piece* piece = &doc->pieces[document_find(doc, pos)];
    const uint32_t offset = piece->offset + (pos - doc->cur_start);
    return piece->added ? *document_added_byte(doc, offset) : document_file_byte(doc, offset);
}

bool document_insert(Document* doc, uint32_t pos, const uint8_t* data, uint32_t size) {
    furi_check(pos <= doc->size);
    if(size == 0) return true;
    if(size > MAX_FILE_SIZE - doc->size) return false;
    // Разрез и новый кусок
    if(!document_reserve_pieces(doc, 2) || !document_reserve_added(doc, size)) return false;

    const uint32_t offset = doc->add_size;
    for(uint32_t i = 0; i < size; i++) {
        *document_added_byte(doc, offset + i) = data[i];
    }
    doc->add_size += size;

    const uint16_t index = document_split(doc, pos);
    Piece* prev = index ? &doc->pieces[index - 1] : NULL;
    if(prev && prev->added && prev->offset + prev->size == offset) {
        // Набор подряд удлиняет предыдущий кусок, а не создаёт новый
        prev->size += size;
    } else {
        document_insert_piece(doc, index, (Piece){.added = 1, .offset = offset, .size = size});
    }
    doc->size += size;
    doc->modified = true;
    document_reset_find(doc);
    return true;
}

bool document_delete(Document* doc, uint32_t pos, uint32_t size) {
    furi_check(pos <= doc->size && size <= doc->size - pos);
    if(size == 0) return true;
    // Два разреза
    if(!document_reserve_pieces(doc, 2)) return false;

    const uint16_t index = document_split(doc, pos);
    uint32_t left = size;
    while(left) {
        Piece* piece = &doc->pieces[index];
        if(piece->size > left) {
            piece->offset += left;
            piece->size -= left;
            break;
        }
        left -= piece->size;
        // Стёрли только что набранное - место в буфере можно использовать снова
        if(piece->added && piece->offset + piece->size == doc->add_size) {
            doc->add_size = piece->offset;
        }
        document_remove_piece(doc, index);
    }
    doc->size -= size;
    doc->modified = true;
    document_reset_find(doc);
    return true;
}

bool document_overwrite(Document* doc, uint32_t pos, uint8_t value) {
    furi_check(pos < doc->size);
    const Piece* piece = &doc->pieces[document_find(doc, pos)];
    if(piece->added) {
        // Каждый добавленный байт входит только в один кусок, можно менять на месте
        *document_added_byte(doc, piece->offset + (pos - doc->cur_start)) = value;
        doc->modified = true;
        return true;
    }
    // Место проверяем заранее, чтобы не остановиться между вставкой и удалением
    if(!document_reserve_pieces(doc, 4) || !document_reserve_added(doc, 1)) return false;
    return document_insert(doc, pos, &value, 1) && document_delete(doc, pos + 1, 1);
}

// **********
// Сохранение
// **********

// Правки не сдвинули исходные байты - достаточно записать изменённые поверх старых
static bool document_can_patch(const Document* doc) {
    if(doc->size != doc->file_size) return false;
    uint32_t pos = 0;
    for(uint16_t i = 0; i < doc->piece_count; i++) {
        const Piece* piece = &doc->pieces[i];
        if(!piece->added && piece->offset != pos) return false;
        pos += piece->size;
    }
    return true;
}

static bool document_write_added(Document* doc, File* file, const Piece* piece) {
    uint32_t done = 0;
    while(done < piece->size) {
        const uint32_t offset = piece->offset + done;
        const uint32_t chunk = MIN(piece->size - done, ADD_BLOCK_SIZE - offset % ADD_BLOCK_SIZE);
        if(storage_file_write(file, document_added_byte(doc, offset), chunk) != chunk) {
            return false;
        }
        done += chunk;
    }
    return true;
}

static DocumentStatus document_patch(Document* doc) {
    // Пока файл открыт на чтение, на запись его не откроют
    storage_file_close(doc->file);
    document_drop_pages(doc);

    const char* path = furi_string_get_cstr(doc->path);
    File* file = storage_file_alloc(doc->storage);
    bool ok = storage_file_open(file, path, FSAM_READ_WRITE, FSOM_OPEN_EXISTING);
    uint32_t pos = 0;
    for(uint16_t i = 0; ok && i < doc->piece_count; i++) {
        const Piece* piece = &doc->pieces[i];
        if(piece->added) {
            ok = storage_file_seek(file, pos, true) && document_write_added(doc, file, piece);
        }
        pos += piece->size;
    }
    // Ошибка записи может проявиться только при закрытии
    ok = storage_file_close(file) && ok;
    storage_file_free(file);

    if(!storage_file_open(doc->file, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        doc->read_error = true;
        ok = false;
    }
    return ok ? DocumentOk : DocumentErrorWrite;
}

static bool document_write_all(Document* doc, File* file) {
    uint8_t* buffer = malloc(COPY_BUFFER_SIZE);
    bool ok = true;
    for(uint16_t i = 0; ok && i < doc->piece_count; i++) {
        const Piece* piece = &doc->pieces[i];
        if(piece->added) {
            ok = document_write_added(doc, file, piece);
            continue;
        }
        ok = storage_file_seek(doc->file, piece->offset, true);
        uint32_t left = piece->size;
        while(ok && left) {
            const uint32_t chunk = MIN(left, COPY_BUFFER_SIZE);
            ok = storage_file_read(doc->file, buffer, chunk) == chunk &&
                 storage_file_write(file, buffer, chunk) == chunk;
            left -= chunk;
        }
    }
    free(buffer);
    return ok;
}

static bool document_check_size(Document* doc, const char* path) {
    FileInfo info;
    return storage_common_stat(doc->storage, path, &info) == FSE_OK && info.size == doc->size;
}

// Весь документ пишется во временный файл рядом, и только потом он заменяет исходный
static DocumentStatus document_rewrite(Document* doc) {
    const char* path = furi_string_get_cstr(doc->path);

    uint64_t total = 0, available = 0;
    if(storage_common_fs_info(doc->storage, STORAGE_EXT_PATH_PREFIX, &total, &available) ==
       FSE_OK) {
        // Прошивка переименовывает копированием, на время замены нужно место под две копии
        uint64_t need = (uint64_t)doc->size + COPY_BUFFER_SIZE;
        if(doc->size > doc->file_size) need += doc->size - doc->file_size;
        if(available < need) return DocumentErrorSpace;
    }

    FuriString* temp = furi_string_alloc();
    uint32_t number = 0;
    do {
        furi_string_printf(temp, "%s.tmp%lu", path, (unsigned long)number++);
    } while(storage_common_exists(doc->storage, furi_string_get_cstr(temp)));
    const char* temp_path = furi_string_get_cstr(temp);

    File* file = storage_file_alloc(doc->storage);
    const bool created = storage_file_open(file, temp_path, FSAM_WRITE, FSOM_CREATE_NEW);
    bool ok = created && document_write_all(doc, file);
    ok = storage_file_close(file) && ok;
    storage_file_free(file);
    ok = ok && document_check_size(doc, temp_path);

    DocumentStatus status = DocumentOk;
    if(!ok) {
        if(created) storage_common_remove(doc->storage, temp_path);
        status = DocumentErrorWrite;
    } else {
        storage_file_close(doc->file);
        document_drop_pages(doc);
        const FS_Error error = storage_common_rename(doc->storage, temp_path, path);
        if(document_check_size(doc, path) && error == FSE_OK) {
            status = document_open(doc, path);
        } else {
            // Исходного файла уже может не быть. Полный текст лежит во временном - работаем с ним
            FURI_LOG_E(TAG, "Replace failed: %s", storage_error_get_desc(error));
            status = document_open(doc, temp_path);
            if(status == DocumentOk) status = DocumentErrorReplace;
        }
    }
    furi_string_free(temp);
    return status;
}

DocumentStatus document_save(Document* doc) {
    furi_check(doc);
    if(!doc->modified) return DocumentOk;
    if(doc->read_error) return DocumentErrorRead;
    if(!document_can_patch(doc)) return document_rewrite(doc);

    const DocumentStatus status = document_patch(doc);
    if(status == DocumentOk) document_revert(doc);
    return status;
}
