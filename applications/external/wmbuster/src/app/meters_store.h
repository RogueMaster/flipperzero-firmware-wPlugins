#pragma once
/* meters.csv codec (the meter table kept across launches) and the rows of
 * the CSV export. No furi includes, so it builds in the host tests. The
 * SD file I/O lives in meters_file.c.
 *
 * meters.csv: a `# wM-Buster meters v3` header, then one meter per line:
 *
 *     MFR,IDHEX,ver,med,rssi,count,enc_count,flags,interval_s,enc_interval_s,last_rtc,frame,enc_frame
 *
 * ver, med and flags are hex bytes; rssi, count (packets of both kinds),
 * enc_count (the encrypted ones), the learned transmit intervals of the two
 * kinds (0 = unknown) and last_rtc (RTC Unix time of the last packet, 0 =
 * unknown) decimal. frame and enc_frame are the latest telegram of each kind in
 * hex, from the L byte on and as received, so an encrypted one stays
 * encrypted; empty = none. flags: bit 1 the encrypted one was decrypted,
 * bit 2 there was a key for it. Lines that do not parse are skipped.
 *
 * Older files still load, without the readings, which can't be turned into a
 * telegram: the meter shows them once it is heard again. Version 2 (written up
 * to 1.15.2):
 *
 *     MFR,IDHEX,ver,med,rssi,count,ci,flags,interval_s,last_rtc,apduhex,last_value,text
 *
 * with flags bit 0 encrypted, bit 1 decrypted, bit 2 key (all three for the
 * telegram the list showed), bit 3 the meter also sends encrypted. Version 1 (up
 * to 1.9.0) lacks interval_s and last_rtc. */

#include <stdbool.h>
#include <stddef.h>

#include "meter.h"
#include "meter_data.h"

#define WMBUS_METERS_HEADER  "# wM-Buster meters v3\n"
#define WMBUS_METERS_VERSION 3
/* Longest meters.csv line, newline and NUL included: two telegrams in hex plus
 * the fixed fields. */
#define WMBUS_METER_LINE_MAX 1152

/* Write one meters.csv line (with '\n', NUL-terminated). Returns the
 * length, or 0 if buf is too small. */
size_t wmbus_meter_format(const WmbusMeter* m, char* buf, size_t n);

/* The format version named by a `#` header line, or 1 when the line is
 * not a version header (files written before the header was versioned
 * are version 1 too). */
unsigned wmbus_meters_header_version(const char* line, size_t len);

/* Parse one meters.csv line (no '\n') of format `version` (1 to 3) into
 * *out. Returns false, leaving *out unspecified, if the line is malformed.
 * A parsed row is marked `restored`, with last_seen_tick 0, an empty RSSI
 * history and no gaps. */
bool wmbus_meter_parse(const char* line, size_t len, unsigned version, WmbusMeterCopy* out);

/* Reads meters.csv row by row from any source: `read` fills up to `n` bytes
 * and returns how many, 0 at the end. Start with wmbus_meters_reader_init. */
typedef size_t (*WmbusMetersReadFn)(void* ctx, void* buf, size_t n);
typedef struct {
    WmbusMetersReadFn read;
    void* ctx;
    size_t len; /* bytes held in line[] */
    unsigned version; /* 1 until a header says otherwise */
    bool eof;
    bool skipping; /* inside a line longer than any we write */
    char line[WMBUS_METER_LINE_MAX];
} WmbusMetersReader;

void wmbus_meters_reader_init(WmbusMetersReader* r, WmbusMetersReadFn read, void* ctx);

/* The next row that parses, into *out; false at the end. */
bool wmbus_meters_reader_next(WmbusMetersReader* r, WmbusMeterCopy* out);

/* The interval of the telegrams in clear, else of the encrypted ones, 0
 * while unknown: what the export carries. */
uint32_t wmbus_meter_interval(const WmbusMeter* m);

/* The CSV export: header line, then one row per meter (with '\n'). `value` is
 * the reading (wmbus_text_summary), "" when there is none. */
const char* wmbus_meter_export_header(void);
size_t wmbus_meter_export_row(const WmbusMeter* m, const char* value, char* buf, size_t n);
/* A buffer long enough for any of them. */
#define WMBUS_METER_EXPORT_MAX 256
#define WMBUS_VALUE_LEN        32
