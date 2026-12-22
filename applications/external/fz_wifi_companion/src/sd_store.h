#pragma once
#include "recorder.h"
#include "capture_name.h"
#include "pcapng.h"
#include "save_scratch.h"
#include <storage/storage.h>

#define FW_FOLDER        "/ext/apps_data/fz_wifi"
#define FW_CAPTURES      FW_FOLDER "/captures"
#define FW_LOGS          FW_FOLDER "/logs"
#define FW_LOG_PATH_SIZE sizeof(FW_LOGS "/session_000000.log")

typedef struct {
    Storage* storage;
    File* file;
    FwSaveScratch* scratch;
    char name[FW_FILENAME_MAX + 1];
    char path[128];
    char partial[144];
    char metadata[144];
    char metadata_partial[160];
    char ssid[33], bssid[18];
    uint32_t epoch;
    FwClockSource clock_source;
    bool automatic, named_capture, pcapng;
    FwNg ng;
    uint32_t file_bytes;
} FwStore;

void fw_store_init(FwStore*, Storage*, FwSaveScratch*);
bool fw_store_create(File* file, const char* path);
bool fw_store_log_path(Storage* storage, char path[FW_LOG_PATH_SIZE]);
bool fw_store_open(FwStore*, const char* name);
bool fw_store_open_budget(FwStore*, const char* name, unsigned attempts);
bool fw_store_open_capture(
    FwStore*,
    const char* name,
    unsigned attempts,
    const char* ssid,
    const char* bssid,
    uint32_t epoch,
    FwClockSource clock_source);
bool fw_store_write(FwStore*, const uint8_t*, size_t);
bool fw_store_finish(FwStore*, const FwCaptureInfo*);
void fw_store_close(FwStore*);
bool fw_store_directories(Storage*);
