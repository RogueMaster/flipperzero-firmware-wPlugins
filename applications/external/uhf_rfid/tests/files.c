// The SD card for tests/shim: a temporary folder on this computer
#include <dirent.h>
#include <stdarg.h>
#include <sys/stat.h>
#include <unistd.h>
#include <dialogs/dialogs.h>
#include <flipper_format/flipper_format.h>
#include <toolbox/path.h>
#include <toolbox/saved_struct.h>

Storage shim_storage = {-1, -1, 0};
DialogsApp shim_dialogs;
const char* shim_picked_file;

// Strings

FuriString* furi_string_alloc(void) {
    return calloc(1, sizeof(FuriString));
}
void furi_shim_string_set(FuriString* string, const char* text) {
    assert(strlen(text) < sizeof(string->text));
    memmove(string->text, text, strlen(text) + 1);
}
FuriString* furi_string_alloc_set(const char* text) {
    FuriString* string = furi_string_alloc();
    furi_shim_string_set(string, text);
    return string;
}
static int cat_vprintf(FuriString* string, const char* format, va_list args) {
    size_t used = strlen(string->text);
    int length = vsnprintf(string->text + used, sizeof(string->text) - used, format, args);
    assert(used + length < sizeof(string->text));
    return length;
}
FuriString* furi_string_alloc_printf(const char* format, ...) {
    FuriString* string = furi_string_alloc();
    va_list args;
    va_start(args, format);
    cat_vprintf(string, format, args);
    va_end(args);
    return string;
}
int furi_string_printf(FuriString* string, const char* format, ...) {
    string->text[0] = 0;
    va_list args;
    va_start(args, format);
    int length = cat_vprintf(string, format, args);
    va_end(args);
    return length;
}
int furi_string_cat_printf(FuriString* string, const char* format, ...) {
    va_list args;
    va_start(args, format);
    int length = cat_vprintf(string, format, args);
    va_end(args);
    return length;
}
void furi_string_cat_str(FuriString* string, const char* text) {
    furi_string_cat_printf(string, "%s", text);
}
void furi_string_free(FuriString* string) {
    free(string);
}
const char* furi_string_get_cstr(const FuriString* string) {
    return string->text;
}
size_t furi_string_size(const FuriString* string) {
    return strlen(string->text);
}
bool furi_string_empty(const FuriString* string) {
    return !string->text[0];
}
void furi_string_reset(FuriString* string) {
    string->text[0] = 0;
}
int furi_string_cmp_str(const FuriString* string, const char* text) {
    return strcmp(string->text, text);
}
bool furi_string_end_with(const FuriString* string, const char* end) {
    size_t length = strlen(string->text), end_length = strlen(end);
    return length >= end_length && !strcmp(string->text + length - end_length, end);
}
void* furi_record_open(const char* name) {
    return strcmp(name, RECORD_STORAGE) ? (void*)&shim_dialogs : (void*)&shim_storage;
}
void furi_record_close(const char* name) {
    UNUSED(name);
}

// Files

const char* shim_path(const char* path) {
    static char paths[2][1200];
    static size_t turn;
    turn = !turn;
    snprintf(paths[turn], sizeof(paths[turn]), "%s%s", getenv("SHIM_SD_CARD"), path);
    return paths[turn];
}
FS_Error storage_common_mkdir(Storage* storage, const char* path) {
    if(!storage->writes_left) return FSE_INTERNAL;
    return mkdir(shim_path(path), 0700) ? FSE_INTERNAL : FSE_OK;
}
FS_Error storage_common_rename(Storage* storage, const char* from, const char* to) {
    if(!storage->renames_left) return FSE_INTERNAL;
    if(storage->failing_rename && !--storage->failing_rename) return FSE_INTERNAL;
    if(storage->renames_left > 0) storage->renames_left--;
    return rename(shim_path(from), shim_path(to)) ? FSE_INTERNAL : FSE_OK;
}
bool storage_simply_remove(Storage* storage, const char* path) {
    UNUSED(storage);
    return !remove(shim_path(path));
}
bool storage_simply_remove_recursive(Storage* storage, const char* path) {
    File file;
    char name[256];
    if(storage_dir_open(&file, path)) {
        while(storage_dir_read(&file, NULL, name, sizeof(name))) {
            FuriString* child = furi_string_alloc_printf("%s/%s", path, name);
            storage_simply_remove_recursive(storage, child->text);
            furi_string_free(child);
        }
        storage_dir_close(&file);
    }
    return storage_simply_remove(storage, path);
}
File* storage_file_alloc(Storage* storage) {
    UNUSED(storage);
    return calloc(1, sizeof(File));
}
void storage_file_free(File* file) {
    assert(!file->dir);
    free(file);
}
bool storage_dir_open(File* file, const char* path) {
    file->dir = opendir(shim_path(path));
    return file->dir;
}
bool storage_dir_read(File* file, void* info, char* name, size_t size) {
    UNUSED(info);
    struct dirent* entry;
    do {
        entry = readdir(file->dir);
        if(!entry) return false;
    } while(entry->d_name[0] == '.');
    snprintf(name, size, "%s", entry->d_name);
    return true;
}
bool storage_dir_close(File* file) {
    if(file->dir) closedir(file->dir);
    file->dir = NULL;
    return true;
}
void path_extract_filename(FuriString* path, FuriString* name, bool trim_extension) {
    const char* slash = strrchr(path->text, '/');
    furi_string_set(name, slash ? slash + 1 : path->text);
    char* dot = strrchr(name->text, '.');
    if(trim_extension && dot) *dot = 0;
}
bool dialog_file_browser_show(
    DialogsApp* dialogs,
    FuriString* result,
    FuriString* path,
    const DialogsFileBrowserOptions* options) {
    UNUSED(dialogs);
    UNUSED(path);
    UNUSED(options);
    if(!shim_picked_file) return false;
    furi_string_set(result, shim_picked_file);
    return true;
}

bool saved_struct_save(
    const char* path,
    const void* data,
    size_t size,
    uint8_t magic,
    uint8_t version) {
    FILE* file = fopen(shim_path(path), "wb");
    if(!file) return false;
    fputc(magic, file);
    fputc(version, file);
    fwrite(data, size, 1, file);
    return !fclose(file);
}
bool saved_struct_load(const char* path, void* data, size_t size, uint8_t magic, uint8_t version) {
    FILE* file = fopen(shim_path(path), "rb");
    if(!file) return false;
    bool loaded = fgetc(file) == magic && fgetc(file) == version &&
                  fread(data, size, 1, file) == 1;
    fclose(file);
    return loaded;
}

// Flipper Format

FlipperFormat* flipper_format_file_alloc(Storage* storage) {
    FlipperFormat* format = calloc(1, sizeof(FlipperFormat));
    format->storage = storage;
    return format;
}
bool flipper_format_file_close(FlipperFormat* format) {
    bool closed = format->file && !fclose(format->file);
    format->file = NULL;
    return closed;
}
void flipper_format_free(FlipperFormat* format) {
    flipper_format_file_close(format);
    free(format);
}
bool flipper_format_file_open_existing(FlipperFormat* format, const char* path) {
    return (format->file = fopen(shim_path(path), "r"));
}
bool flipper_format_file_open_always(FlipperFormat* format, const char* path) {
    return (format->file = fopen(shim_path(path), "w"));
}
bool flipper_format_rewind(FlipperFormat* format) {
    rewind(format->file);
    return true;
}
static bool write_line(FlipperFormat* format, const char* key, const char* value) {
    if(!format->storage->writes_left) return false;
    if(format->storage->writes_left > 0) format->storage->writes_left--;
    return fprintf(format->file, "%s: %s\n", key, value) > 0;
}
static bool read_line(FlipperFormat* format, const char* key, char* value, size_t size) {
    char line[1024];
    while(fgets(line, sizeof(line), format->file)) {
        line[strcspn(line, "\r\n")] = 0;
        size_t length = strlen(key);
        if(strncmp(line, key, length) || strncmp(line + length, ": ", 2)) continue;
        snprintf(value, size, "%s", line + length + 2);
        return true;
    }
    return false;
}
bool flipper_format_read_uint32(
    FlipperFormat* format,
    const char* key,
    uint32_t* data,
    uint16_t size) {
    char value[1024];
    assert(size == 1);
    if(!read_line(format, key, value, sizeof(value))) return false;
    return sscanf(value, "%u", data) == 1;
}
bool flipper_format_key_exist(FlipperFormat* format, const char* key) {
    char value[1024];
    long position = ftell(format->file);
    rewind(format->file);
    bool found = read_line(format, key, value, sizeof(value));
    fseek(format->file, position, SEEK_SET);
    return found;
}
bool flipper_format_write_uint32(
    FlipperFormat* format,
    const char* key,
    const uint32_t* data,
    uint16_t size) {
    char value[16];
    assert(size == 1);
    snprintf(value, sizeof(value), "%u", *data);
    return write_line(format, key, value);
}
bool flipper_format_read_hex(FlipperFormat* format, const char* key, uint8_t* data, uint16_t size) {
    char value[1024];
    if(!read_line(format, key, value, sizeof(value))) return false;
    const char* text = value;
    for(uint16_t i = 0; i < size; i++) {
        unsigned byte;
        int used;
        if(sscanf(text, "%2x%n", &byte, &used) != 1) return false;
        data[i] = byte;
        text += used;
    }
    return true;
}
bool flipper_format_write_hex(
    FlipperFormat* format,
    const char* key,
    const uint8_t* data,
    uint16_t size) {
    char value[1024] = "";
    size_t used = 0;
    for(uint16_t i = 0; i < size; i++) {
        used += snprintf(value + used, sizeof(value) - used, i ? " %02X" : "%02X", data[i]);
    }
    return write_line(format, key, value);
}
bool flipper_format_read_header(FlipperFormat* format, FuriString* type, uint32_t* version) {
    return read_line(format, "Filetype", type->text, sizeof(type->text)) &&
           flipper_format_read_uint32(format, "Version", version, 1);
}
bool flipper_format_write_header_cstr(FlipperFormat* format, const char* type, uint32_t version) {
    return write_line(format, "Filetype", type) &&
           flipper_format_write_uint32(format, "Version", &version, 1);
}
