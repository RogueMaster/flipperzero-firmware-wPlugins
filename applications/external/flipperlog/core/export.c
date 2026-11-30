#include "export.h"

#include <furi_hal.h>
#include <storage/storage.h>

#include "../config.h"

static void flipperlog_export_file_name(FuriString* file_name) {
    DateTime now;

    furi_hal_rtc_get_datetime(&now);
    furi_string_printf(
        file_name,
        "log_%04u%02u%02u_%02u%02u%02u.txt",
        now.year,
        now.month,
        now.day,
        now.hour,
        now.minute,
        now.second);
}

static bool
    flipperlog_export_read_line(FlipperLogStore* store, uint32_t* sequence, FuriString* out) {
    bool found = false;

    flipperlog_store_lock(store);

    const uint32_t first_sequence = flipperlog_store_first_sequence(store);
    const size_t count = flipperlog_store_count(store);

    // ? lines keep arriving while the file is written, and the oldest may be gone by now
    if(*sequence < first_sequence) {
        *sequence = first_sequence;
    }

    if(*sequence - first_sequence < count) {
        const FlipperLogLine* line = flipperlog_store_get(store, *sequence - first_sequence);

        if(line->type != FlipperLogRecordTypeRaw) {
            furi_string_cat_printf(
                out,
                "%s %lu %s\n",
                flipperlog_record_type_word(line->type),
                line->uptime,
                line->text);
        } else {
            furi_string_cat_printf(out, "%s\n", line->text);
        }

        (*sequence)++;
        found = true;
    }

    flipperlog_store_unlock(store);

    return found;
}

static bool flipperlog_export_flush(File* file, FuriString* chunk) {
    const size_t size = furi_string_size(chunk);
    const bool written = storage_file_write(file, furi_string_get_cstr(chunk), size) == size;

    furi_string_reset(chunk);

    return written;
}

FlipperLogExportStatus flipperlog_export_save(FlipperLogStore* store, FuriString* file_name) {
    furi_assert(store);
    furi_assert(file_name);

    flipperlog_store_lock(store);
    uint32_t sequence = flipperlog_store_first_sequence(store);
    const uint32_t end = sequence + flipperlog_store_count(store);
    flipperlog_store_unlock(store);

    if(sequence == end) {
        return FlipperLogExportStatusEmpty;
    }

    flipperlog_export_file_name(file_name);
    FURI_LOG_I(
        FLIPPERLOG_TAG, "Saving %lu lines to %s", end - sequence, furi_string_get_cstr(file_name));

    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    FuriString* path = furi_string_alloc_printf(
        "%s/%s", STORAGE_APP_DATA_PATH_PREFIX, furi_string_get_cstr(file_name));
    FuriString* chunk = furi_string_alloc();

    bool saved =
        storage_file_open(file, furi_string_get_cstr(path), FSAM_WRITE, FSOM_CREATE_ALWAYS);
    FURI_LOG_I(FLIPPERLOG_TAG, "File open: %s", saved ? "ok" : storage_file_get_error_desc(file));

    while(saved && sequence < end && flipperlog_export_read_line(store, &sequence, chunk)) {
        if(furi_string_size(chunk) >= FLIPPERLOG_EXPORT_CHUNK_SIZE) {
            saved = flipperlog_export_flush(file, chunk);
        }
    }

    if(saved && furi_string_size(chunk) > 0) {
        saved = flipperlog_export_flush(file, chunk);
    }

    FURI_LOG_I(FLIPPERLOG_TAG, "Save %s", saved ? "finished" : "failed");

    if(storage_file_is_open(file)) {
        storage_file_close(file);
    }
    storage_file_free(file);
    furi_string_free(chunk);
    furi_string_free(path);
    furi_record_close(RECORD_STORAGE);

    return saved ? FlipperLogExportStatusSaved : FlipperLogExportStatusFailed;
}
