#pragma once

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdbool.h>

typedef struct {
    int unused;
} Storage;
typedef struct {
    FILE* ptr;
    int error;
} File;
typedef struct {
    unsigned year, month, day, hour, minute, second;
} DateTime;
typedef struct {
    int unused;
} SubGhzDevice;
typedef enum {
    InputKeyUp,
    InputKeyDown,
    InputKeyLeft,
    InputKeyRight,
    InputKeyOk,
    InputKeyBack
} InputKey;
typedef enum {
    InputTypeShort,
    InputTypeLong,
    InputTypeRepeat
} InputType;
typedef struct {
    InputKey key;
    InputType type;
} InputEvent;
enum {
    FSAM_READ,
    FSAM_WRITE,
    FSAM_READ_WRITE,
    FSOM_OPEN_EXISTING,
    FSOM_CREATE_ALWAYS,
    FSOM_CREATE_NEW,
    FSOM_OPEN_ALWAYS,
    FSE_OK,
    FSE_NOT_EXIST,
    FSE_EXIST,
    FSE_INTERNAL,
    FuriHalSubGhzPresetOok650Async,
    FuriHalSubGhzPresetOok270Async
};
typedef int FS_Error;
#define APP_DATA_PATH(path)           path
#define RECORD_STORAGE                "storage"
#define SUBGHZ_DEVICE_CC1101_INT_NAME "cc1101_int"
static Storage sd;
static SubGhzDevice device;
static bool radio_started, radio_rx;
static uint32_t tick, tuned;
static int rssi;
static unsigned rssi_reads;
static size_t open_storage_records, live_file_handles;
static unsigned storage_file_opens;
static bool short_write;
static void furi_hal_rtc_get_datetime(DateTime* time) {
    *time = (DateTime){2026, 11, 29, 19, 32, 21};
}
static void* furi_record_open(const char* id) {
    assert(id);
    if(strcmp(id, RECORD_STORAGE)) return NULL;
    ++open_storage_records;
    return &sd;
}
static void furi_record_close(const char* id) {
    assert(id);
    if(!strcmp(id, RECORD_STORAGE)) {
        assert(open_storage_records);
        --open_storage_records;
    }
}
static File* storage_file_alloc(Storage* storage) {
    assert(storage == &sd && open_storage_records);
    File* file = calloc(1, sizeof(File));
    assert(file);
    ++live_file_handles;
    return file;
}
static bool storage_file_open(File* file, const char* path, int access, int mode) {
    ++storage_file_opens;
    if(mode == FSOM_OPEN_EXISTING && access == FSAM_READ)
        file->ptr = fopen(path, "rb");
    else if(mode == FSOM_CREATE_ALWAYS)
        file->ptr = fopen(path, "wb");
    else if(mode == FSOM_CREATE_NEW)
        file->ptr = fopen(path, "wbx");
    else {
        file->ptr = fopen(path, "r+b");
        if(!file->ptr) file->ptr = fopen(path, "w+b");
    }
    file->error = file->ptr ? FSE_OK :
                              (errno == ENOENT ? FSE_NOT_EXIST :
                                                 (errno == EEXIST ? FSE_EXIST : FSE_INTERNAL));
    return file->ptr != NULL;
}
static bool storage_file_close(File* file) {
    if(!file->ptr) return false;
    const int result = fclose(file->ptr);
    file->ptr = NULL;
    return result == 0;
}
static uint64_t storage_file_size(File* file) {
    const long prior = ftell(file->ptr);
    assert(!fseek(file->ptr, 0, SEEK_END));
    const long end = ftell(file->ptr);
    assert(!fseek(file->ptr, prior, SEEK_SET));
    return end;
}
static bool storage_file_seek(File* file, uint32_t offset, bool from_start) {
    return fseek(file->ptr, offset, from_start ? SEEK_SET : SEEK_CUR) == 0;
}
static size_t storage_file_read(File* file, void* data, size_t size) {
    return fread(data, 1, size, file->ptr);
}
static size_t storage_file_write(File* file, const void* data, size_t size) {
    if(short_write) {
        short_write = false;
        size /= 2;
    }
    return fwrite(data, 1, size, file->ptr);
}
static bool storage_file_sync(File* file) {
    return fflush(file->ptr) == 0;
}
static void storage_file_free(File* file) {
    assert(!file->ptr && live_file_handles);
    --live_file_handles;
    free(file);
}
static FS_Error storage_file_get_error(File* file) {
    return file->error;
}
static FS_Error storage_common_remove(Storage* storage, const char* path) {
    assert(storage == &sd);
    return remove(path) == 0 ? FSE_OK : FSE_NOT_EXIST;
}
static bool furi_hal_subghz_is_frequency_valid(uint32_t hz) {
    return hz > 0;
}
static uint32_t furi_get_tick(void) {
    return tick;
}
static uint32_t furi_ms_to_ticks(uint32_t ms) {
    return ms;
}
static void subghz_devices_init(void) {
    assert(!radio_started);
    radio_started = true;
}
static void subghz_devices_deinit(void) {
    assert(!radio_rx);
    radio_started = false;
}
static const SubGhzDevice* subghz_devices_get_by_name(const char* name) {
    assert(radio_started && strcmp(name, SUBGHZ_DEVICE_CC1101_INT_NAME) == 0);
    return &device;
}
static void subghz_devices_idle(const SubGhzDevice* radio) {
    assert(radio_started && radio == &device);
    radio_rx = false;
}
static void subghz_devices_sleep(const SubGhzDevice* radio) {
    subghz_devices_idle(radio);
}
static void subghz_devices_load_preset(const SubGhzDevice* radio, int preset, void* config) {
    assert(radio == &device && !radio_rx && !config);
    assert(preset == FuriHalSubGhzPresetOok650Async || preset == FuriHalSubGhzPresetOok270Async);
}
static uint32_t subghz_devices_set_frequency(const SubGhzDevice* radio, uint32_t hz) {
    assert(radio == &device && !radio_rx);
    tuned = hz;
    return hz;
}
static void subghz_devices_flush_rx(const SubGhzDevice* radio) {
    assert(radio == &device && !radio_rx);
}
static void subghz_devices_set_rx(const SubGhzDevice* radio) {
    assert(radio == &device && tuned);
    radio_rx = true;
}
static float subghz_devices_get_rssi(const SubGhzDevice* radio) {
    assert(radio == &device && radio_rx);
    ++rssi_reads;
    return rssi;
}

#define UNUSED(value) (void)(value)
static const int gpio_speaker = 1;
static bool speaker_owned, async_rx, mirror;
static float tone;
static bool furi_hal_speaker_acquire(uint32_t timeout) {
    assert((timeout == 30 || timeout == 0) && !speaker_owned);
    speaker_owned = true;
    return true;
}
static void furi_hal_speaker_release(void) {
    assert(speaker_owned && !async_rx && !mirror);
    speaker_owned = false;
    tone = 0;
}
static void furi_hal_speaker_start(float frequency, float volume) {
    assert(speaker_owned && !mirror && frequency > 0 && volume > 0);
    tone = frequency;
}
static void furi_hal_speaker_stop(void) {
    assert(speaker_owned);
    tone = 0;
}
static void subghz_devices_set_async_mirror_pin(const SubGhzDevice* radio, const int* pin) {
    assert(radio == &device && speaker_owned && !async_rx);
    mirror = pin != NULL;
}
static void subghz_devices_start_async_rx(
    const SubGhzDevice* radio,
    void (*callback)(bool, uint32_t, void*),
    void* data) {
    assert(radio == &device && speaker_owned && mirror && !async_rx && !radio_rx);
    callback(true, 50, data);
    async_rx = radio_rx = true;
}
static void subghz_devices_stop_async_rx(const SubGhzDevice* radio) {
    assert(radio == &device && async_rx);
    async_rx = radio_rx = false;
}
#include "canvas_mock.h"
