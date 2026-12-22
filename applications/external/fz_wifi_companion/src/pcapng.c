#include "pcapng.h"
#include <stdio.h>
#include <string.h>

static uint32_t get32(const uint8_t* p) {
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static void put32(uint8_t* p, uint32_t n) {
    for(unsigned i = 0; i < 4; ++i)
        p[i] = (uint8_t)(n >> (8 * i));
}
bool fw_ng_chunk(FwNg* s, const uint8_t* p, size_t n, FwNgWrite write, void* ctx) {
    if(!n || n > 256 || s->source_bytes > 3u * 1048576u + 24u - n)
        return false;
    if(!s->started) {
        if(n != 24 || get32(p) != 0xa1b2c3d4 || get32(p + 4) != 0x00040002 ||
           get32(p + 16) != 2319 || get32(p + 20) != 127)
            return false;
        uint8_t header[60] = {0};
        put32(header, 0x0a0d0d0a);
        put32(header + 4, 28);
        put32(header + 8, 0x1a2b3c4d);
        header[12] = 1;
        memset(header + 16, 255, 8);
        put32(header + 24, 28);
        put32(header + 28, 1);
        put32(header + 32, 32);
        header[36] = 127;
        put32(header + 40, 2319);
        header[44] = 9;
        header[46] = 1;
        header[48] = 6;
        put32(header + 56, 32);
        if(!write(ctx, header, sizeof(header)))
            return false;
        s->started = true;
        s->source_bytes = 24;
        return true;
    }
    size_t source_size = n;
    if(!s->remaining) {
        if(n < 16 || get32(p + 4) >= 1000000)
            return false;
        uint32_t length = get32(p + 8);
        if(length < 15 || length > 2319 || length != get32(p + 12) || n > length + 16)
            return false;
        s->packet_length = s->remaining = length;
        s->timestamp = (uint64_t)get32(p) * 1000000 + get32(p + 4);
        uint8_t header[28] = {0};
        put32(header, 6);
        put32(header + 4, 32 + ((length + 3) & ~3u));
        put32(header + 12, (uint32_t)(s->timestamp >> 32));
        put32(header + 16, (uint32_t)s->timestamp);
        put32(header + 20, length);
        put32(header + 24, length);
        if(!write(ctx, header, sizeof(header)))
            return false;
        p += 16;
        n -= 16;
    }
    if(n > s->remaining || (n && !write(ctx, p, n)))
        return false;
    s->remaining -= (uint32_t)n;
    if(!s->remaining) {
        uint8_t end[7] = {0};
        unsigned padding = (4 - (s->packet_length & 3)) & 3;
        put32(end + padding, 32 + ((s->packet_length + 3) & ~3u));
        if(!write(ctx, end, padding + 4))
            return false;
        ++s->records;
    }
    s->source_bytes += (uint32_t)source_size;
    return true;
}
bool fw_ng_summary_begin(const FwNg* s, size_t json_size, FwNgSummary* summary, FwNgWrite write,
                         void* ctx) {
    if(!s->started || s->remaining || json_size > 16000)
        return false;
    char prefix[192];
    int n = snprintf(prefix, sizeof(prefix),
                     "FZWIFI_META_V1\n{\"schema\":\"fz-wifi.capture\",\"version\":1,"
                     "\"source_format\":\"pcap-radiotap\",\"source_records\":%lu,"
                     "\"source_bytes\":%lu,\"capture\":",
                     (unsigned long)s->records, (unsigned long)s->source_bytes);
    if(n < 0 || (size_t)n >= sizeof(prefix))
        return false;
    size_t comment_size = (size_t)n + json_size + 1;
    if(comment_size > 16384)
        return false;
    summary->padding = (unsigned)((4 - (comment_size & 3)) & 3);
    summary->block_length = (uint32_t)(32 + comment_size + summary->padding);
    uint8_t header[24] = {0};
    put32(header, 5);
    put32(header + 4, summary->block_length);
    put32(header + 12, (uint32_t)(s->timestamp >> 32));
    put32(header + 16, (uint32_t)s->timestamp);
    header[20] = 1;
    header[22] = (uint8_t)comment_size;
    header[23] = (uint8_t)(comment_size >> 8);
    return write(ctx, header, sizeof(header)) && write(ctx, (const uint8_t*)prefix, (size_t)n);
}
bool fw_ng_summary_end(const FwNgSummary* summary, FwNgWrite write, void* ctx) {
    uint8_t tail[12] = {'}'};
    if(summary->padding > 3)
        return false;
    put32(tail + 1 + summary->padding + 4, summary->block_length);
    return write(ctx, tail, 9 + summary->padding);
}
