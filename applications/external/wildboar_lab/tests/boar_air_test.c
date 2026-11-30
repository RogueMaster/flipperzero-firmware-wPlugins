
#include <assert.h>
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
    InputKeyOk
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
    FSOM_OPEN_ALWAYS,
    FSE_OK,
    FSE_NOT_EXIST,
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
static size_t open_storage_records, live_file_handles;
static void furi_hal_rtc_get_datetime(DateTime* time) {
    *time = (DateTime){2026, 11, 29, 19, 32, 21};
}
static void* furi_record_open(const char* id) {
    assert(id);
    ++open_storage_records;
    return &sd;
}
static void furi_record_close(const char* id) {
    assert(id && open_storage_records);
    --open_storage_records;
}
static File* storage_file_alloc(Storage* storage) {
    assert(storage == &sd && open_storage_records);
    File* file = calloc(1, sizeof(File));
    assert(file);
    ++live_file_handles;
    return file;
}
static bool storage_file_open(File* file, const char* path, int access, int mode) {
    if(mode == FSOM_OPEN_EXISTING && access == FSAM_READ)
        file->ptr = fopen(path, "rb");
    else if(mode == FSOM_CREATE_ALWAYS)
        file->ptr = fopen(path, "wb");
    else {
        file->ptr = fopen(path, "r+b");
        if(!file->ptr) file->ptr = fopen(path, "w+b");
    }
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
    return file->ptr ? FSE_INTERNAL : FSE_NOT_EXIST;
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
    return rssi;
}

#define UNUSED(value) (void)(value)
static const int gpio_speaker = 1;
static bool speaker_owned, async_rx, mirror;
static bool furi_hal_speaker_acquire(uint32_t timeout) {
    assert(timeout == 30 && !speaker_owned);
    speaker_owned = true;
    return true;
}
static void furi_hal_speaker_release(void) {
    assert(speaker_owned && !async_rx && !mirror);
    speaker_owned = false;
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
#include "../boar_air.c"

static void input(BoarAir* air, InputKey key, InputType type) {
    boar_air_input(air, &(InputEvent){key, type});
}
static void step(BoarAir* air, unsigned ms, int level) {
    tick += ms;
    rssi = level;
    assert(boar_air_poll(air));
}
int main(void) {
    remove(BOAR_LOG_PATH);
    remove("favorite-0.v1");
    BoarAir air = {0};
    boar_air_init(&air);
    boar_air_open(&air, BoarAirRf);
    assert(radio_started && radio_rx && tuned == 433920000);
    assert(!boar_air_poll(&air));
    input(&air, InputKeyRight, InputTypeShort);
    assert(tuned == 433945000);
    input(&air, InputKeyUp, InputTypeLong);
    assert(air.channel.wide);
    input(&air, InputKeyDown, InputTypeLong);
    assert(air.pulse_monitor && speaker_owned && async_rx);
    input(&air, InputKeyLeft, InputTypeShort);
    assert(air.pulse_monitor && async_rx && tuned == 433920000);
    input(&air, InputKeyRight, InputTypeShort);
    input(&air, InputKeyDown, InputTypeLong);
    assert(!air.pulse_monitor && radio_rx && !speaker_owned);
    input(&air, InputKeyDown, InputTypeLong);
    step(&air, 80, -82);
    input(&air, InputKeyOk, InputTypeShort);
    assert(!strcmp(air.status, "Reading logged"));
    input(&air, InputKeyOk, InputTypeLong);
    assert(!strcmp(air.status, "Favorite saved"));
    boar_air_close(&air);
    assert(!speaker_owned && !mirror && !async_rx);
    boar_air_open(&air, BoarAirScan);
    assert(tuned == 315000000 && !air.scan_log);
    input(&air, InputKeyOk, InputTypeShort);
    step(&air, 120, -62);
    assert(air.scan_hits == 1 && air.last_hit.frequency == 315000000 && tuned == 390000000);
    for(unsigned i = 0; i < 5; ++i)
        step(&air, 120, -95);
    step(&air, 120, -65);
    assert(air.scan_hits == 1);
    input(&air, InputKeyRight, InputTypeShort);
    assert(air.scan_source == BoarScanFavorites && air.scan_count == 1 && tuned == 433945000);
    step(&air, 120, -95);
    assert(air.scan_hits == 0 && tuned == 433945000);
    input(&air, InputKeyLeft, InputTypeShort);
    assert(air.scan_source == BoarScanDefault && air.scan_count == 6 && tuned == 315000000);
    input(&air, InputKeyLeft, InputTypeShort);
    assert(air.scan_source == BoarScanBand779 && air.scan_count == 597 && tuned == 779000000);
    for(size_t index = 1; index < air.scan_count; ++index) {
        step(&air, 120, -95);
        assert(tuned == 779000000 + index * BoarScanStepHz);
    }
    input(&air, InputKeyOk, InputTypeShort);
    assert(!air.scan_log);
    step(&air, 120, -65);
    assert(air.scan_hits == 1 && air.last_hit.frequency == 928000000 && tuned == 779000000);
    input(&air, InputKeyOk, InputTypeLong);
    assert(air.view == BoarAirRf && tuned == 928000000 && air.channel.wide);
    assert(!boar_air_back(&air));
    assert(air.view == BoarAirScan && air.scan_source == BoarScanBand779 && tuned == 779000000);
    assert(!air.scan_log && air.scan_hits == 0);
    input(&air, InputKeyLeft, InputTypeShort);
    assert(air.scan_source == BoarScanBand387 && air.scan_count == 309 && tuned == 387000000);
    input(&air, InputKeyLeft, InputTypeShort);
    assert(air.scan_source == BoarScanBand300 && air.scan_count == 193 && tuned == 300000000);
    boar_air_close(&air);
    assert(!radio_started && !radio_rx && air.channel.frequency == 928000000 && air.channel.wide);
    boar_air_open(&air, BoarAirLog);
    assert(!strcmp(air.log_line, "2026-11-29 19:32:21,315000000,-062,A,W\n"));
    input(&air, InputKeyUp, InputTypeShort);
    assert(!strcmp(air.log_line, "2026-11-29 19:32:21,433945000,-082,M,W\n"));
    input(&air, InputKeyOk, InputTypeShort);
    assert(air.view == BoarAirRf && tuned == 433945000 && air.channel.wide);
    step(&air, 80, -63);
    input(&air, InputKeyOk, InputTypeShort);
    assert(!boar_air_back(&air));
    assert(air.view == BoarAirLog && air.log_index == 2);
    assert(!strcmp(air.log_line, "2026-11-29 19:32:21,433945000,-082,M,W\n"));
    input(&air, InputKeyDown, InputTypeShort);
    assert(air.log_index == 1);
    assert(!strcmp(air.log_line, "2026-11-29 19:32:21,315000000,-062,A,W\n"));
    input(&air, InputKeyDown, InputTypeShort);
    assert(air.log_index == 0);
    assert(!strcmp(air.log_line, "2026-11-29 19:32:21,433945000,-063,M,W\n"));
    BoarAir restarted = {0};
    boar_air_init(&restarted);
    boar_air_open(&restarted, BoarAirMemory);
    assert(restarted.memories[0].frequency == 433945000 && restarted.memories[0].wide);
    input(&restarted, InputKeyOk, InputTypeShort);
    assert(restarted.view == BoarAirRf && tuned == 433945000);
    assert(!boar_air_back(&restarted));
    assert(restarted.view == BoarAirMemory && restarted.memory_index == 0);
    input(&restarted, InputKeyOk, InputTypeLong);
    assert(!restarted.memories[0].frequency);
    boar_air_open(&restarted, BoarAirScan);
    input(&restarted, InputKeyRight, InputTypeShort);
    assert(restarted.scan_source == BoarScanBand300);
    boar_air_close(&restarted);
    char text[18];
    frequency_text(text, sizeof(text), 433945000);
    assert(!strcmp(text, "433.945 MHz"));

    for(size_t i = 0; i < 100; ++i) {
        boar_air_open(&restarted, BoarAirRf);
        input(&restarted, InputKeyDown, InputTypeLong);
        assert(boar_air_wait(&restarted) == 80);
        step(&restarted, 80, -80);
        input(&restarted, InputKeyOk, InputTypeShort);
        assert(boar_air_back(&restarted));
        assert(!radio_started && !radio_rx && !async_rx && !speaker_owned && !mirror);
        assert(boar_air_wait(&restarted) == FuriWaitForever);

        boar_air_open(&restarted, BoarAirScan);
        assert(boar_air_wait(&restarted) == 120);
        step(&restarted, 120, -95);
        assert(boar_air_back(&restarted));

        boar_air_open(&restarted, BoarAirLog);
        assert(restarted.log_line[0] && boar_air_back(&restarted));
        assert(!open_storage_records && !live_file_handles && !radio_started);
    }
}
