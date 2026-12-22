#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef bool (*FwNgWrite)(void*, const uint8_t*, size_t);
typedef struct {
    uint32_t source_bytes, records, remaining, packet_length;
    uint64_t timestamp;
    bool started;
} FwNg;
typedef struct {
    uint32_t block_length;
    unsigned padding;
} FwNgSummary;

/* The board sends one 24-byte header, then chunks within a single record.
 * A record's first chunk includes its complete 16-byte header. Every received
 * byte is represented by output before success; no ACK depends on buffered RAM. */
bool fw_ng_chunk(FwNg*, const uint8_t*, size_t, FwNgWrite, void*);
bool fw_ng_summary_begin(const FwNg*, size_t json_size, FwNgSummary*, FwNgWrite, void*);
bool fw_ng_summary_end(const FwNgSummary*, FwNgWrite, void*);
