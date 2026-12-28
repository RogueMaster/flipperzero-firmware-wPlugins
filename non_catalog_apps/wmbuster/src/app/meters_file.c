/* meters.csv (the meter table kept across launches) and the CSV export on
 * the SD card. The line formats are in meters_store.c. */

#include "wmbus_app_i.h"
#include "meters_db.h"
#include "meters_merge.h"
#include "meters_store.h"
#include "meters_swap.h"

#include <datetime/datetime.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* One line at a time: the table is ~20 KB as text, too big to buffer.
 * The buffers are allocated only while a file is read or written. */
#define LINE_CAP WMBUS_METER_LINE_MAX

/* A save is written beside meters.csv, which holds rows the table may not
 * have (meters_merge.h), and then takes its place. */
static const MetersSwapPaths k_paths = {
    .csv = WMBUS_APP_METERS_FILE,
    .tmp = WMBUS_APP_METERS_FILE ".tmp",
    .ok = WMBUS_APP_METERS_FILE ".ok",
};

static size_t file_read(void* ctx, void* buf, size_t n) {
    return storage_file_read(ctx, buf, n);
}

static bool file_rewind(void* ctx) {
    return storage_file_seek(ctx, 0, true);
}

void wmbus_meters_load(WmbusApp* app) {
    const char* path = meters_swap_settle(app->storage, &k_paths);
    const size_t free_before = memmgr_get_free_heap();
    File* file = storage_file_alloc(app->storage);
    if(!storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        storage_file_free(file); /* no file yet: start with an empty list */
        return;
    }
    WmbusMetersReader* reader = malloc(sizeof(*reader));
    /* A line is parsed here first: whether it gets a row depends on the heap. */
    WmbusMeterCopy* parsed = malloc(sizeof(*parsed));
    /* All of it is freed below, so it must not cost rows. */
    const size_t held = meter_table_held(free_before, memmgr_get_free_heap());
    wmbus_meters_reader_init(reader, file_read, file);
    while(app->meters.count < WMBUS_MAX_METERS && wmbus_meters_reader_next(reader, parsed))
        meter_table_load(&app->meters, &app->favourites, meters_db_spare(app, held), &parsed->m);
    free(parsed);
    free(reader);
    storage_file_close(file);
    storage_file_free(file);
}

bool wmbus_meters_save(WmbusApp* app) {
    /* The old file and the new one are open at once. */
    if(!wmbus_heap_has(wmbus_meters_merge_heap() + 2 * WMBUS_OPEN_FILE_HEAP)) {
        FURI_LOG_W("wmbuster", "meters.csv not saved: no memory");
        return false;
    }
    storage_simply_mkdir(app->storage, WMBUS_APP_DATA_DIR);
    MetersSwap swap;
    /* First, as it may still have to put the old file in place. */
    if(!meters_swap_begin(&swap, app->storage, &k_paths)) return false;
    File* in = storage_file_alloc(app->storage);
    const WmbusMetersOld old = {.read = file_read, .rewind = file_rewind, .ctx = in};
    bool have_old = storage_file_open(in, k_paths.csv, FSAM_READ, FSOM_OPEN_EXISTING);
    /* A file that is there but can't be read is left alone. */
    bool ok = have_old || storage_file_get_error(in) == FSE_NOT_EXIST;
    ok = ok &&
         wmbus_meters_merge(
             have_old ? &old : NULL, &app->meters, &app->favourites, meters_swap_write, &swap);
    /* A read error looks like the end of the file. */
    if(have_old && storage_file_get_error(in) != FSE_OK) ok = false;
    if(have_old) storage_file_close(in);
    storage_file_free(in);
    return meters_swap_end(&swap, ok);
}

bool wmbus_meters_saved_only(WmbusApp* app, const MeterTable* table, size_t* count) {
    *count = 0;
    if(!wmbus_heap_has(wmbus_meters_merge_heap() + WMBUS_OPEN_FILE_HEAP)) return false;
    File* file = storage_file_alloc(app->storage);
    if(storage_file_open(
           file, meters_swap_settle(app->storage, &k_paths), FSAM_READ, FSOM_OPEN_EXISTING)) {
        const WmbusMetersOld old = {.read = file_read, .rewind = file_rewind, .ctx = file};
        *count = wmbus_meters_left_out(&old, table, &app->favourites);
        storage_file_close(file);
    }
    storage_file_free(file);
    return true;
}

bool wmbus_meters_clear(Storage* storage) {
    return meters_swap_clear(storage, &k_paths);
}

size_t wmbus_meters_export_heap(void) {
    return sizeof(WmbusMeterCopy) + LINE_CAP + WMBUS_OPEN_FILE_HEAP;
}

int wmbus_meters_export(WmbusApp* app, char* name, size_t name_cap) {
    DateTime dt;
    furi_hal_rtc_get_datetime(&dt);
    snprintf(
        name,
        name_cap,
        "meters_%04u%02u%02u_%02u%02u%02u.csv",
        dt.year,
        dt.month,
        dt.day,
        dt.hour,
        dt.minute,
        dt.second);
    char path[128];
    snprintf(path, sizeof(path), "%s/%s", WMBUS_APP_EXPORT_DIR, name);

    storage_simply_mkdir(app->storage, WMBUS_APP_DATA_DIR);
    storage_simply_mkdir(app->storage, WMBUS_APP_EXPORT_DIR);
    File* file = storage_file_alloc(app->storage);
    if(!storage_file_open(file, path, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        storage_file_free(file);
        return -1;
    }
    const char* hdr = wmbus_meter_export_header();
    size_t hl = strlen(hdr);
    bool ok = storage_file_write(file, hdr, hl) == hl;

    /* Copy one row at a time under the lock and write it outside, so the
     * worker never waits on the SD card. */
    WmbusMeterCopy* row = malloc(sizeof(*row));
    char* line = malloc(LINE_CAP);
    int written = 0;
    for(size_t i = 0; ok; i++) {
        furi_mutex_acquire(app->lock, FuriWaitForever);
        bool have = i < app->meters.count;
        if(have) wmbus_meter_copy(row, app->meters.rows[i]);
        furi_mutex_release(app->lock);
        if(!have) break;
        size_t n = wmbus_meter_export_row(&row->m, line, LINE_CAP);
        if(n) {
            ok = storage_file_write(file, line, n) == n;
            if(ok) written++;
        }
    }
    free(line);
    free(row);
    storage_file_close(file);
    storage_file_free(file);
    return ok ? written : -1;
}
