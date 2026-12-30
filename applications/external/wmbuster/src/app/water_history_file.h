#pragma once
/* The telegrams behind the water history on the SD card, for one meter:
 *
 *     history/ABC_12345678.csv    the newer ones
 *     history/ABC_12345678.old    the ones before them
 *
 * One line per day, `<RTC Unix time>,<bytes>,<telegram in hex>`, from the L byte
 * on and as received, so an encrypted one stays encrypted. When the .csv has
 * reached 32 KB it takes the place of the .old: a meter has 64 KB at most, and
 * nothing is copied that a power cut could spoil. A line that was cut short does
 * not have its bytes and is skipped, and the next one starts on a new line.
 *
 * Needs only the storage API, which the host tests replace. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <storage/storage.h>

#define WATER_HISTORY_FILE_MAX (32u * 1024u)
/* Longest line, newline and NUL included: time, length, 256 bytes in hex. */
#define WATER_HISTORY_LINE_MAX 532
/* So much from the end of the files is read for the page: a line for each
 * reading, whatever its length. */
#define WATER_HISTORY_READ_MAX (32u * WATER_HISTORY_LINE_MAX)

/* About 0.7 KB: on the heap, not on the 3 KB stack. */
typedef struct {
    char path[64], old[64];
    char buf[WATER_HISTORY_LINE_MAX + 1];
    size_t len, at;
    bool skip; /* drop bytes up to the next newline */
} WaterHistoryFile;

/* `dir` is the folder, without a slash at the end. */
void water_history_file_init(WaterHistoryFile* f, const char* dir, uint16_t manuf, uint32_t id);

/* Append the telegram heard at `ts`, unless the last line is of the same day
 * already. False when the card refused. */
bool water_history_file_add(
    WaterHistoryFile* f,
    Storage* storage,
    uint32_t ts,
    const uint8_t* frame,
    size_t len);

/* Hand over the latest telegrams, oldest first. `want` is asked by the time
 * alone, before the bytes are read; `frame` is valid during the call. False
 * when there is no file. */
typedef struct {
    bool (*want)(void* ctx, uint32_t ts);
    void (*telegram)(void* ctx, uint32_t ts, const uint8_t* frame, size_t len);
    void* ctx;
} WaterHistorySink;
bool water_history_file_read(WaterHistoryFile* f, Storage* storage, const WaterHistorySink* sink);
