/* Load / save favourites.csv on the SD card. The text format is in
 * favourites.c. */

#include "wmbus_app_i.h"

/* 32 lines of "ABC,12345678\n" plus the header comment. */
#define FAVOURITES_FILE_MAX 512

void wmbus_favourites_load(Storage* storage, WmbusFavourites* f) {
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, WMBUS_APP_FAVOURITES_FILE, FSAM_READ, FSOM_OPEN_EXISTING)) {
        char buf[FAVOURITES_FILE_MAX];
        size_t n = storage_file_read(file, buf, sizeof(buf));
        wmbus_favourites_parse(buf, n, f);
        storage_file_close(file);
    }
    /* No file yet: nothing pinned. */
    storage_file_free(file);
}

bool wmbus_favourites_save(Storage* storage, const WmbusFavourites* f) {
    char buf[FAVOURITES_FILE_MAX];
    size_t n = wmbus_favourites_format(f, buf, sizeof(buf));
    if(n == 0 || !wmbus_heap_has(WMBUS_OPEN_FILE_HEAP)) return false;
    storage_simply_mkdir(storage, WMBUS_APP_DATA_DIR);
    File* file = storage_file_alloc(storage);
    bool ok = storage_file_open(file, WMBUS_APP_FAVOURITES_FILE, FSAM_WRITE, FSOM_CREATE_ALWAYS);
    if(ok) {
        ok = storage_file_write(file, buf, n) == n;
        storage_file_close(file);
    }
    storage_file_free(file);
    return ok;
}
