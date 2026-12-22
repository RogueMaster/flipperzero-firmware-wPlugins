#pragma once
#include "protocol.h"

typedef struct {
    uint64_t offset_us, last_us;
    uint32_t bytes, records, remaining;
    uint8_t header[24];
    bool awaiting_header;
} FwPcapJoin;
bool fw_join_begin(FwPcapJoin*, uint64_t offset_us);
/* Board DATA contract: header alone, then chunks from ONE record, whose first chunk
 * includes all 16 header bytes. Never ACK a buffered, unsynced header fragment.
 * Caller uses a copy of this state and commits it ONLY after write+sync succeeds. */
bool fw_join_chunk(FwPcapJoin*, const uint8_t*, size_t, uint8_t out[FW_CHUNK_MAX], size_t*);
