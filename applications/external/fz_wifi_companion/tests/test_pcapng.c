#include "pcapng.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned checks, calls, fail_call;
static uint8_t output[32768];
static size_t used;
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        ++checks;                                                                                  \
        if(!(x)) {                                                                                 \
            fprintf(stderr, "line %d: %s\n", __LINE__, #x);                                        \
            exit(1);                                                                               \
        }                                                                                          \
    } while(0)
static bool write_bytes(void* ctx, const uint8_t* p, size_t n) {
    (void)ctx;
    if(++calls == fail_call)
        return false;
    CHECK(used + n <= sizeof(output));
    memcpy(output + used, p, n);
    used += n;
    return true;
}
static uint32_t get32(const uint8_t* p) {
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static void put32(uint8_t* p, uint32_t n) {
    for(unsigned i = 0; i < 4; ++i)
        p[i] = (uint8_t)(n >> (8 * i));
}
static const uint8_t global[24] = {0xd4, 0xc3, 0xb2, 0xa1, 2,  0, 4, 0, 0,   0, 0, 0,
                                   0,    0,    0,    0,    15, 9, 0, 0, 127, 0, 0, 0};
static FwNg begin(void) {
    FwNg state = {0};
    used = calls = fail_call = 0;
    CHECK(fw_ng_chunk(&state, global, 24, write_bytes, NULL));
    CHECK(used == 60);
    return state;
}
int main(void) {
    for(unsigned length = 15; length <= 2319; ++length) {
        FwNg state = begin();
        uint8_t record[2335] = {0};
        put32(record, 1700000000);
        put32(record + 4, 123456);
        put32(record + 8, length);
        put32(record + 12, length);
        for(unsigned i = 0; i < length; ++i)
            record[16 + i] = (uint8_t)i;
        size_t pos = 0, total = 16 + length;
        while(pos < total) {
            size_t n = pos ? (length % 255) + 1 : 16;
            if(n > total - pos)
                n = total - pos;
            CHECK(fw_ng_chunk(&state, record + pos, n, write_bytes, NULL));
            pos += n;
        }
        CHECK(state.records == 1 && state.source_bytes == 24 + total && !state.remaining);
        CHECK(used == 60 + 32 + ((length + 3) & ~3u));
        CHECK(get32(output + 60) == 6 && get32(output + 80) == length);
        CHECK(!memcmp(output + 88, record + 16, length));
        CHECK((((uint64_t)get32(output + 72) << 32) | get32(output + 76)) == 1700000000123456ull);
        CHECK(get32(output + used - 4) == used - 60);
        FwNgSummary summary;
        CHECK(fw_ng_summary_begin(&state, 2, &summary, write_bytes, NULL));
        CHECK(write_bytes(NULL, (const uint8_t*)"{}", 2));
        CHECK(fw_ng_summary_end(&summary, write_bytes, NULL));
        CHECK(get32(output + used - 4) == summary.block_length);
    }
    FwNg state = begin();
    FwNgSummary summary;
    CHECK(!fw_ng_summary_begin(&state, 16384, &summary, write_bytes, NULL));
    CHECK(!fw_ng_chunk(&state, global, 0, write_bytes, NULL));
    CHECK(!fw_ng_chunk(&state, global, 15, write_bytes, NULL));
    uint8_t record[32] = {0};
    put32(record + 8, 16);
    put32(record + 12, 16);
    CHECK(fw_ng_chunk(&state, record, 16, write_bytes, NULL));
    CHECK(!fw_ng_summary_begin(&state, 2, &summary, write_bytes, NULL));
    CHECK(!fw_ng_chunk(&state, record, 17, write_bytes, NULL));
    for(unsigned fail = 1; fail <= 4; ++fail) {
        state = begin();
        fail_call = calls + fail;
        bool ok = fw_ng_chunk(&state, record, 32, write_bytes, NULL);
        if(fail <= 3)
            CHECK(!ok);
        else
            CHECK(ok && !fw_ng_summary_begin(&state, 2, &summary, write_bytes, NULL));
    }
    printf("PCAPNG streaming: %u checks passed\n", checks);
    return 0;
}
