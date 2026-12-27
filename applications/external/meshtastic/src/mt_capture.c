// SPDX-License-Identifier: GPL-3.0-only
#include "mt_capture.h"

#include <datetime/datetime.h>
#include <furi_hal_rtc.h>

#define TAG                "MtCapture"
// What is written reaches the card this often: a battery that dies takes this much at most.
#define MT_CAPTURE_SYNC_MS 5000

struct MtCapture {
    Storage* storage;
    FuriMutex* mutex;
    File* file; // NULL when not capturing
    uint32_t start_tick;
    uint32_t last_sync;
};

MtCapture* mt_capture_alloc(Storage* storage) {
    MtCapture* capture = malloc(sizeof(MtCapture));
    memset(capture, 0, sizeof(MtCapture));
    capture->storage = storage;
    capture->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    return capture;
}

void mt_capture_free(MtCapture* capture) {
    mt_capture_stop(capture);
    furi_mutex_free(capture->mutex);
    free(capture);
}

bool mt_capture_start(MtCapture* capture, uint32_t start_epoch) {
    mt_capture_stop(capture);
    DateTime t;
    furi_hal_rtc_get_datetime(&t);
    FuriString* path = furi_string_alloc_printf(
        APP_DATA_PATH("capture-%04u%02u%02u-%02u%02u%02u.mtcap"),
        t.year,
        t.month,
        t.day,
        t.hour,
        t.minute,
        t.second);
    const uint8_t header[16] = {
        'M',
        'T',
        'C',
        'A',
        'P',
        1,
        0,
        0,
        (uint8_t)start_epoch,
        (uint8_t)(start_epoch >> 8),
        (uint8_t)(start_epoch >> 16),
        (uint8_t)(start_epoch >> 24),
        0,
        0,
        0,
        0};
    File* file = storage_file_alloc(capture->storage);
    bool ok =
        storage_file_open(file, furi_string_get_cstr(path), FSAM_WRITE, FSOM_CREATE_ALWAYS) &&
        storage_file_write(file, header, sizeof(header)) == sizeof(header);
    FURI_LOG_I(TAG, "%s: %s", furi_string_get_cstr(path), ok ? "capturing" : "could not be made");
    furi_string_free(path);
    if(!ok) {
        storage_file_close(file);
        storage_file_free(file);
        return false;
    }
    furi_mutex_acquire(capture->mutex, FuriWaitForever);
    capture->start_tick = capture->last_sync = furi_get_tick();
    capture->file = file;
    furi_mutex_release(capture->mutex);
    return true;
}

void mt_capture_stop(MtCapture* capture) {
    furi_mutex_acquire(capture->mutex, FuriWaitForever);
    File* file = capture->file;
    capture->file = NULL;
    furi_mutex_release(capture->mutex);
    if(file) {
        storage_file_close(file);
        storage_file_free(file);
    }
}

bool mt_capture_running(MtCapture* capture) {
    return capture->file != NULL;
}

void mt_capture_frame(MtCapture* capture, const uint8_t* frame, size_t len) {
    if(!capture->file || len > UINT16_MAX) return;
    furi_mutex_acquire(capture->mutex, FuriWaitForever);
    if(capture->file) {
        uint32_t now = furi_get_tick();
        uint32_t ms = (now - capture->start_tick) * 1000 / furi_kernel_get_tick_frequency();
        const uint8_t head[6] = {
            (uint8_t)ms,
            (uint8_t)(ms >> 8),
            (uint8_t)(ms >> 16),
            (uint8_t)(ms >> 24),
            (uint8_t)len,
            (uint8_t)(len >> 8)};
        // A card that is full or gone ends the capture; the app goes on.
        if(storage_file_write(capture->file, head, sizeof(head)) != sizeof(head) ||
           storage_file_write(capture->file, frame, len) != len) {
            FURI_LOG_W(TAG, "write failed: capture ended");
            storage_file_close(capture->file);
            storage_file_free(capture->file);
            capture->file = NULL;
        } else if(now - capture->last_sync > furi_ms_to_ticks(MT_CAPTURE_SYNC_MS)) {
            storage_file_sync(capture->file);
            capture->last_sync = now;
        }
    }
    furi_mutex_release(capture->mutex);
}
