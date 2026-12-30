/**
 * Origin and destination of a train by its number, looked up in timetable.bin on
 * the SD card (tools/make_timetable.py). One table is installed with the app; a
 * newer one in the app's data folder, put there by the companion page or by hand,
 * takes its place.
 */
#pragma once

#include <storage/storage.h>

/** Station names are GB2312, zero padded */
#define LBJ_STATION_BYTES 10

typedef struct LbjTimetable LbjTimetable;

typedef struct {
    uint32_t date; /**< of the data, as the number 20261229; 0 = there is no table */
    uint16_t trains;
    bool synced; /**< from the data folder, not the one installed with the app */
} LbjTimetableInfo;

typedef struct {
    uint8_t origin[LBJ_STATION_BYTES];
    uint8_t destination[LBJ_STATION_BYTES];
} LbjTrainEnds;

LbjTimetable* lbj_timetable_alloc(Storage* storage);
void lbj_timetable_free(LbjTimetable* timetable);

/** Look for tables again and use the newest. A file is never kept open, so it can
 * be replaced while the app runs. */
void lbj_timetable_rescan(LbjTimetable* timetable);

const LbjTimetableInfo* lbj_timetable_get_info(const LbjTimetable* timetable);

/**
 * @param train_class  class letters as received; only single letters are listed
 * @param number       train number digits
 * @return false if the train is not in the table
 */
bool lbj_timetable_find(
    LbjTimetable* timetable,
    const char* train_class,
    const char* number,
    LbjTrainEnds* ends);
