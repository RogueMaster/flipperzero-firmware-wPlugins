#include "pcap_join.h"
#include <string.h>
static uint32_t le32(const uint8_t* p) {
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static void put32(uint8_t* p, uint32_t v) {
    for(unsigned i = 0; i < 4; ++i)
        p[i] = (uint8_t)(v >> (i * 8));
}
bool fw_join_begin(FwPcapJoin* j, uint64_t offset_us) {
    if(j->remaining || j->awaiting_header || offset_us / 1000000 > UINT32_MAX)
        return false;
    j->awaiting_header = true;
    j->offset_us = offset_us;
    return true;
}
bool fw_join_chunk(FwPcapJoin* j, const uint8_t* data, size_t n, uint8_t out[FW_CHUNK_MAX],
                   size_t* size) {
    *size = 0;
    if(!n || n > FW_CHUNK_MAX)
        return false;
    bool record_header = !j->awaiting_header && !j->remaining;
    if(j->awaiting_header) {
        if(n != 24)
            return false;
        if(j->bytes && memcmp(j->header, data, 24))
            return false;
        j->awaiting_header = false;
        if(j->bytes)
            return true;
        memcpy(j->header, data, 24);
    } else if(!j->remaining) {
        if(n < 16 || le32(data + 4) >= 1000000)
            return false;
        uint32_t len = le32(data + 8);
        if(len < 15 || len > 2319 || len != le32(data + 12) || n > len + 16)
            return false;
        uint64_t timestamp = (uint64_t)le32(data) * 1000000 + le32(data + 4) + j->offset_us;
        if(timestamp / 1000000 > UINT32_MAX || (j->records && timestamp < j->last_us))
            return false;
        j->last_us = timestamp;
        j->remaining = len + 16;
    } else if(n > j->remaining)
        return false;
    if(j->bytes > 3u * FW_BYTE_LIMIT + 24u - n)
        return false;
    memcpy(out, data, n);
    if(record_header) {
        put32(out, (uint32_t)(j->last_us / 1000000));
        put32(out + 4, (uint32_t)(j->last_us % 1000000));
    }
    if(j->remaining) {
        j->remaining -= (uint32_t)n;
        if(!j->remaining)
            ++j->records;
    }
    *size = n;
    j->bytes += (uint32_t)n;
    return true;
}
