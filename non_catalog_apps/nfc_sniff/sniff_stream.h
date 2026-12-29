/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "sniff_ring.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SNIFF_LONG_FRAME_BYTES 4096U
/* About 430 page reads or 80 replies of 256 bytes. Offsets are 16 bits: below 64 KiB. */
#define SNIFF_LOG_BYTES        24576U
#define SNIFF_LOG_HEADER       15U
#define SNIFF_LOG_INDEX        2U
/* Physical upper bound (zero-payload records). There is no fixed frame table. */
#define SNIFF_LOG_FRAMES       (SNIFF_LOG_BYTES / (SNIFF_LOG_HEADER + SNIFF_LOG_INDEX))

typedef enum {
    SniffIntegrityNA,
    SniffIntegrityMatch,
    SniffIntegrityDiff
} SniffIntegrity;

typedef struct {
    uint64_t start, end;
    uint16_t size, bits, parity_errors;
    char direction;
    bool truncated;
    SniffIntegrity crc, bcc;
    const uint8_t* data;
    const uint8_t* parity_bad;
} SniffLogView;

typedef struct {
    uint64_t total;
    uint32_t write_pos;
    uint32_t cycles;
} SniffDmaCursor;

typedef struct {
    /* Records grow up, 16-bit record offsets grow down in this same arena.
     * Record: flags8, start64, duration32, bits16, data, optional parity map.
     * Size is ceil(bits/8); good-parity records have no parity-map allocation. */
    uint8_t data[SNIFF_LOG_BYTES];
    uint16_t count;
    uint16_t used;
    uint16_t readers;
    uint16_t cards;
    uint32_t gaps;
    uint16_t payload_bytes;
    bool full;
    bool limited;
} SniffLog;

_Static_assert(sizeof(SniffLog) == 24592, "A larger log takes memory from the capture ring");

/* Copy a stable snapshot from DMA SRAM with aligned volatile word loads when
 * possible. Caller must check the DMA cursor again before consuming the copy. */
void sniff_copy_samples(uint8_t* to, const volatile uint8_t* from, size_t count);

uint16_t sniff_log_free(const SniffLog* log);
/* Copies integrity results without revalidating frame context. True means the
 * record was stored, even when it used the final available bytes. A capacity
 * refusal sets full; invalid input is rejected without mutation. */
bool sniff_log_append_data(SniffLog* log, const SniffLogView* view);
/* View pointers are valid only while the log is immutable. */
bool sniff_log_get(const SniffLog* log, size_t index, SniffLogView* view);
/* Changes only the CRC and BCC result of a message. */
void sniff_log_mark(SniffLog* log, size_t index, SniffIntegrity crc, SniffIntegrity bcc);

/* Different for each protocol, so it is in its plugin (protocols/).
 * Post-capture pass. Updates only CRC/BCC result bits, preserving raw bytes,
 * parity markers, times, gap/partial flags and storage consumption. */
bool sniff_log_validate(SniffLog* log);
