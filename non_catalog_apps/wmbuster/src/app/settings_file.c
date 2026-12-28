/* Load / save settings.txt on the SD card. The text format is in settings.c. */

#include "wmbus_app_i.h"

#define SETTINGS_FILE_MAX 256 /* the file we write is under 130 bytes */

void wmbus_settings_load(Storage* storage, WmbusSettings* s) {
    File* f = storage_file_alloc(storage);
    if(storage_file_open(f, WMBUS_APP_SETTINGS_FILE, FSAM_READ, FSOM_OPEN_EXISTING)) {
        char buf[SETTINGS_FILE_MAX];
        size_t n = storage_file_read(f, buf, sizeof(buf));
        wmbus_settings_parse(buf, n, s);
        storage_file_close(f);
    }
    /* No file yet: keep the defaults already in *s. */
    storage_file_free(f);
}

bool wmbus_settings_save(Storage* storage, const WmbusSettings* s) {
    char buf[SETTINGS_FILE_MAX];
    size_t n = wmbus_settings_format(s, buf, sizeof(buf));
    if(n == 0 || !wmbus_heap_has(WMBUS_OPEN_FILE_HEAP)) return false;
    storage_simply_mkdir(storage, WMBUS_APP_DATA_DIR);
    File* f = storage_file_alloc(storage);
    bool ok = storage_file_open(f, WMBUS_APP_SETTINGS_FILE, FSAM_WRITE, FSOM_CREATE_ALWAYS);
    if(ok) {
        ok = storage_file_write(f, buf, n) == n;
        storage_file_close(f);
    }
    storage_file_free(f);
    return ok;
}
