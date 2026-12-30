#include "lbj_timetable.h"

#include <furi.h>

#define TAG "LbjTimetable"

#define TABLE_BUNDLED_PATH APP_ASSETS_PATH("timetable.bin")
#define TABLE_SYNCED_DIR   STORAGE_APP_DATA_PATH_PREFIX
/* Any name like "timetable 2.bin" counts: phones number repeated downloads */
#define TABLE_NAME_BEGIN   "timetable"
#define TABLE_NAME_END     ".bin"
#define TABLE_NAME_SIZE    64

#define TABLE_MAGIC   "LBJT"
#define TABLE_VERSION 1

typedef struct {
    char magic[4];
    uint8_t version;
    uint8_t station_bytes;
    uint8_t train_bytes;
    uint8_t reserved;
    uint32_t date;
    uint16_t stations;
    uint16_t trains;
} FURI_PACKED LbjTableHeader;

typedef struct {
    uint8_t train_class;
    uint8_t reserved;
    uint16_t number;
    uint16_t origin;
    uint16_t destination;
} FURI_PACKED LbjTableTrain;

struct LbjTimetable {
    File* file;
    File* dir;
    FuriString* path; /**< the table in use */
    LbjTimetableInfo info;
};

/* Leaves the file open when it is a complete table */
static bool lbj_timetable_open(LbjTimetable* timetable, const char* path, LbjTableHeader* header) {
    File* file = timetable->file;
    if(storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING) &&
       storage_file_read(file, header, sizeof(*header)) == sizeof(*header) &&
       memcmp(header->magic, TABLE_MAGIC, sizeof(header->magic)) == 0 &&
       header->version == TABLE_VERSION && header->station_bytes == LBJ_STATION_BYTES &&
       header->train_bytes == sizeof(LbjTableTrain) && header->trains > 0 &&
       storage_file_size(file) == sizeof(*header) +
                                      (uint32_t)header->stations * LBJ_STATION_BYTES +
                                      (uint32_t)header->trains * sizeof(LbjTableTrain)) {
        return true;
    }
    storage_file_close(file);
    return false;
}

/* Take this table if it is newer than the one in use */
static void lbj_timetable_consider(LbjTimetable* timetable, const char* path, bool synced) {
    LbjTableHeader header;
    if(!lbj_timetable_open(timetable, path, &header)) {
        FURI_LOG_W(TAG, "No usable timetable at %s", path);
        return;
    }
    storage_file_close(timetable->file);

    if(header.date > timetable->info.date) {
        timetable->info.date = header.date;
        timetable->info.trains = header.trains;
        timetable->info.synced = synced;
        furi_string_printf(timetable->path, "%s", path);
    }
}

LbjTimetable* lbj_timetable_alloc(Storage* storage) {
    LbjTimetable* timetable = malloc(sizeof(LbjTimetable));
    timetable->file = storage_file_alloc(storage);
    timetable->dir = storage_file_alloc(storage);
    timetable->path = furi_string_alloc();
    lbj_timetable_rescan(timetable);
    return timetable;
}

void lbj_timetable_free(LbjTimetable* timetable) {
    furi_check(timetable);
    furi_string_free(timetable->path);
    storage_file_free(timetable->dir);
    storage_file_free(timetable->file);
    free(timetable);
}

void lbj_timetable_rescan(LbjTimetable* timetable) {
    furi_check(timetable);
    memset(&timetable->info, 0, sizeof(timetable->info));
    lbj_timetable_consider(timetable, TABLE_BUNDLED_PATH, false);

    if(storage_dir_open(timetable->dir, TABLE_SYNCED_DIR)) {
        const size_t begin = strlen(TABLE_NAME_BEGIN);
        const size_t end = strlen(TABLE_NAME_END);
        char name[TABLE_NAME_SIZE];
        char path[sizeof(TABLE_SYNCED_DIR) + sizeof(name)];
        FileInfo info;
        while(storage_dir_read(timetable->dir, &info, name, sizeof(name))) {
            size_t length = strlen(name);
            if(file_info_is_dir(&info) || length < begin + end ||
               strncmp(name, TABLE_NAME_BEGIN, begin) != 0 ||
               strcmp(name + length - end, TABLE_NAME_END) != 0) {
                continue;
            }
            snprintf(path, sizeof(path), "%s/%s", TABLE_SYNCED_DIR, name);
            lbj_timetable_consider(timetable, path, true);
        }
    }
    storage_dir_close(timetable->dir);
}

const LbjTimetableInfo* lbj_timetable_get_info(const LbjTimetable* timetable) {
    furi_check(timetable);
    return &timetable->info;
}

static bool lbj_timetable_read(File* file, uint32_t offset, void* data, size_t size) {
    return storage_file_seek(file, offset, true) && storage_file_read(file, data, size) == size;
}

/* Class and number as one value, in the order of the table */
static uint32_t lbj_timetable_key(uint8_t train_class, uint16_t number) {
    return ((uint32_t)train_class << 16) | number;
}

static bool lbj_timetable_search(
    LbjTimetable* timetable,
    const LbjTableHeader* header,
    uint32_t key,
    LbjTrainEnds* ends) {
    const uint32_t stations = sizeof(*header);
    const uint32_t trains = stations + (uint32_t)header->stations * LBJ_STATION_BYTES;

    uint32_t low = 0;
    uint32_t high = header->trains;
    while(low < high) {
        uint32_t mid = (low + high) / 2;
        LbjTableTrain train;
        if(!lbj_timetable_read(
               timetable->file, trains + mid * sizeof(train), &train, sizeof(train))) {
            return false;
        }
        uint32_t found = lbj_timetable_key(train.train_class, train.number);
        if(found == key) {
            return train.origin < header->stations && train.destination < header->stations &&
                   lbj_timetable_read(
                       timetable->file,
                       stations + (uint32_t)train.origin * LBJ_STATION_BYTES,
                       ends->origin,
                       LBJ_STATION_BYTES) &&
                   lbj_timetable_read(
                       timetable->file,
                       stations + (uint32_t)train.destination * LBJ_STATION_BYTES,
                       ends->destination,
                       LBJ_STATION_BYTES);
        }
        if(found < key) {
            low = mid + 1;
        } else {
            high = mid;
        }
    }
    return false;
}

bool lbj_timetable_find(
    LbjTimetable* timetable,
    const char* train_class,
    const char* number,
    LbjTrainEnds* ends) {
    furi_check(timetable);
    if(train_class[0] < 'A' || train_class[0] > 'Z' || train_class[1] != '\0') return false;

    uint32_t value = 0;
    for(const char* digit = number; *digit; digit++) {
        if(*digit < '0' || *digit > '9') return false;
        value = value * 10 + (uint32_t)(*digit - '0');
        if(value > UINT16_MAX) return false;
    }
    if(value == 0 || timetable->info.date == 0) return false;

    LbjTableHeader header;
    if(!lbj_timetable_open(timetable, furi_string_get_cstr(timetable->path), &header))
        return false;
    bool found = lbj_timetable_search(
        timetable, &header, lbj_timetable_key((uint8_t)train_class[0], (uint16_t)value), ends);
    storage_file_close(timetable->file);
    return found;
}
