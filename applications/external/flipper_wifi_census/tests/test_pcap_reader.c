#include "include/domain/wc_pcap_reader.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    int count;
    size_t last_len;
    uint8_t first_byte[8];
} Collector;

static void collect(void* ctx, const uint8_t* frame, size_t len) {
    Collector* c = ctx;
    if(c->count < 8) {
        c->first_byte[c->count] = frame[0];
    }
    c->last_len = len;
    c->count++;
}

// Little-endian pcap global header, linktype 105.
static const uint8_t k_gh[24] = {0xD4, 0xC3, 0xB2, 0xA1, 0x02, 0x00, 0x04, 0x00,
                                 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                                 0x00, 0x10, 0x00, 0x00, 105,  0x00, 0x00, 0x00};

static void put_rec(uint8_t* buf, size_t* o, const uint8_t* frame, uint32_t len) {
    memset(buf + *o, 0, 8); // timestamp
    buf[*o + 8] = (uint8_t)len;
    buf[*o + 9] = (uint8_t)(len >> 8);
    buf[*o + 10] = 0;
    buf[*o + 11] = 0;
    buf[*o + 12] = (uint8_t)len; // orig_len
    buf[*o + 13] = (uint8_t)(len >> 8);
    buf[*o + 14] = 0;
    buf[*o + 15] = 0;
    memcpy(buf + *o + 16, frame, len);
    *o += 16 + len;
}

static void test_reads_records(void) {
    uint8_t f1[24];
    uint8_t f2[30];
    memset(f1, 0x11, sizeof(f1));
    f1[0] = 0x40;
    memset(f2, 0x22, sizeof(f2));
    f2[0] = 0x40;

    uint8_t buf[256];
    size_t o = 0;
    memcpy(buf, k_gh, 24);
    o = 24;
    put_rec(buf, &o, f1, sizeof(f1));
    put_rec(buf, &o, f2, sizeof(f2));

    Collector c = {0};
    assert(wc_pcap_read(buf, o, collect, &c));
    assert(c.count == 2);
    assert(c.last_len == sizeof(f2));
    assert(c.first_byte[0] == 0x40 && c.first_byte[1] == 0x40);
}

static void test_rejects_bad(void) {
    Collector c = {0};
    uint8_t bad[24];
    memcpy(bad, k_gh, 24);
    bad[0] = 0x00; // bad magic
    assert(!wc_pcap_read(bad, sizeof(bad), collect, &c));
    assert(c.count == 0);

    uint8_t wrong_lt[24];
    memcpy(wrong_lt, k_gh, 24);
    wrong_lt[20] = 127; // radiotap, unsupported
    assert(!wc_pcap_read(wrong_lt, sizeof(wrong_lt), collect, &c));

    // Truncated record length must not over-read.
    uint8_t trunc[24 + 16 + 4];
    memcpy(trunc, k_gh, 24);
    size_t o = 24;
    uint8_t f[100];
    memset(f, 0, sizeof(f));
    // claim incl_len=100 but only provide 4 bytes
    trunc[o + 8] = 100;
    trunc[o + 9] = 0;
    trunc[o + 10] = 0;
    trunc[o + 11] = 0;
    Collector c2 = {0};
    assert(wc_pcap_read(trunc, sizeof(trunc), collect, &c2)); // header ok
    assert(c2.count == 0); // record dropped, no over-read
}

// Streaming must see exactly the same frames as reading the whole buffer, including when the
// window has to refill mid-file.
typedef struct {
    const uint8_t* data;
    size_t len;
} PullSrc;

static size_t pull_from(const void* ctx, size_t offset, uint8_t* buf, size_t cap) {
    const PullSrc* s = ctx;
    if(offset >= s->len) {
        return 0;
    }
    size_t n = s->len - offset;
    if(n > cap) {
        n = cap;
    }
    memcpy(buf, s->data + offset, n);
    return n;
}

static uint32_t g_stream_frames = 0;
static uint32_t g_stream_bytes = 0;
static void count_frame(void* ctx, const uint8_t* frame, size_t len) {
    (void)ctx;
    assert(frame[0] == 0x40 && frame[len - 1] == (uint8_t)g_stream_frames);
    g_stream_frames++;
    g_stream_bytes += (uint32_t)len;
}

static uint32_t g_buf_frames = 0;
static uint32_t g_buf_bytes = 0;
static void count_frame_buf(void* ctx, const uint8_t* frame, size_t len) {
    (void)ctx;
    (void)frame;
    g_buf_frames++;
    g_buf_bytes += (uint32_t)len;
}

static void test_stream_matches_whole_buffer(void) {
    // Enough records to force the window to refill more than once.
    static uint8_t pcap[40000];
    size_t o = 0;
    const uint8_t hdr[24] = {0xD4, 0xC3, 0xB2, 0xA1, 2, 0, 4, 0, 0,   0, 0, 0,
                             0,    0,    0,    0,    0, 4, 0, 0, 105, 0, 0, 0};
    memcpy(pcap, hdr, sizeof(hdr));
    o = sizeof(hdr);
    uint16_t made = 0;
    while(o + 16 + 300 < sizeof(pcap)) {
        const uint32_t fl = 300;
        memset(pcap + o, 0, 8);
        pcap[o + 8] = (uint8_t)fl;
        pcap[o + 9] = (uint8_t)(fl >> 8);
        pcap[o + 10] = 0;
        pcap[o + 11] = 0;
        pcap[o + 12] = pcap[o + 8];
        pcap[o + 13] = pcap[o + 9];
        pcap[o + 14] = 0;
        pcap[o + 15] = 0;
        memset(pcap + o + 16, 0x40, fl); // probe-request frame control
        pcap[o + 16 + fl - 1] = (uint8_t)made;
        o += 16 + fl;
        made++;
    }
    assert(made > 100);

    assert(wc_pcap_read(pcap, o, count_frame_buf, NULL));
    PullSrc src = {.data = pcap, .len = o};
    assert(wc_pcap_stream(pull_from, &src, count_frame, NULL));
    assert(g_buf_frames == made);
    assert(g_stream_frames == g_buf_frames);
    assert(g_stream_bytes == g_buf_bytes);
}

static void be32(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static void le32(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

typedef void (*Put32)(uint8_t* p, uint32_t v);

// A global header plus one record of `incl` bytes, in either byte order.
static size_t
    build(uint8_t* buf, bool little, uint32_t linktype, uint32_t incl, size_t frame_bytes) {
    const Put32 put = little ? le32 : be32;
    memset(buf, 0, 24 + 16 + frame_bytes);
    put(buf, 0xA1B2C3D4u);
    if(little) {
        memcpy(buf, (const uint8_t[]){0xD4, 0xC3, 0xB2, 0xA1}, 4);
    }
    put(buf + 20, linktype);
    put(buf + 24 + 8, incl);
    put(buf + 24 + 12, incl);
    memset(buf + 24 + 16, 0x40, frame_bytes);
    return 24 + 16 + frame_bytes;
}

static void test_both_byte_orders_read_the_same_records(void) {
    for(int order = 0; order < 2; order++) {
        static uint8_t buf[24 + 16 + 4096];
        const bool little = order == 0;
        Collector c = {0};
        size_t n = build(buf, little, 105, 300, 300);
        assert(wc_pcap_read(buf, n, collect, &c));
        assert(c.count == 1 && c.last_len == 300);

        // Any stray high byte in the link type or a record length makes it something else.
        for(int byte = 1; byte < 4; byte++) {
            static uint8_t bad[24 + 16 + 4096];
            n = build(bad, little, 105, 20, 20);
            bad[little ? 20 + byte : 23 - byte] = 1;
            c = (Collector){0};
            assert(!wc_pcap_read(bad, n, collect, &c));

            n = build(bad, little, 105, 20, 20);
            bad[24 + (little ? 8 + byte : 11 - byte)] = 1;
            c = (Collector){0};
            assert(wc_pcap_read(bad, n, collect, &c));
            assert(c.count == 0); // a length longer than the bytes there, or over the cap
        }
    }
}

static void test_a_header_alone_and_a_zero_length_record_are_valid(void) {
    Collector c = {0};
    assert(wc_pcap_read(k_gh, sizeof(k_gh), collect, &c));
    assert(c.count == 0);

    uint8_t buf[24 + 16];
    size_t n = build(buf, true, 105, 0, 0);
    assert(n == sizeof(buf));
    uint8_t padded[sizeof(buf) + 16];
    memcpy(padded, buf, n);
    assert(wc_pcap_read(padded, n, collect, &c));
    assert(c.count == 1 && c.last_len == 0);
}

static void test_trailing_bytes_short_of_a_record_header_are_ignored(void) {
    static uint8_t buf[24 + 2 * (16 + 20)];
    size_t n = build(buf, true, 105, 20, 20);
    memset(buf + n, 0, 16);
    le32(buf + n + 8, 20);
    le32(buf + n + 12, 20);
    memset(buf + n + 16, 0x40, 20); // a whole second record sits right after the cut
    Collector c = {0};
    assert(wc_pcap_read(buf, n + 10, collect, &c));
    assert(c.count == 1);
}

static void test_the_largest_frame_is_read_and_one_more_is_not(void) {
    static uint8_t buf[24 + 16 + 4097];
    Collector c = {0};
    size_t n = build(buf, true, 105, 4096, 4096);
    assert(wc_pcap_read(buf, n, collect, &c));
    assert(c.count == 1 && c.last_len == 4096);
    n = build(buf, true, 105, 4097, 4097);
    c = (Collector){0};
    assert(wc_pcap_read(buf, n, collect, &c));
    assert(c.count == 0);
}

typedef struct {
    const uint8_t* data;
    size_t len;
    int pulls;
} CountedSrc;

static size_t pull_counted(const void* ctx, size_t offset, uint8_t* buf, size_t cap) {
    CountedSrc* s = (CountedSrc*)ctx;
    s->pulls++;
    if(offset >= s->len) {
        return 0;
    }
    size_t n = s->len - offset;
    if(n > cap) {
        n = cap;
    }
    memcpy(buf, s->data + offset, n);
    return n;
}

static void test_stream_pulls_once_while_the_records_fit_the_window(void) {
    static uint8_t buf[24 + 16 + 20];
    size_t n = build(buf, true, 105, 20, 20);
    CountedSrc src = {.data = buf, .len = n};
    Collector c = {0};
    {
        const bool ok = wc_pcap_stream(pull_counted, &src, collect, &c);
        assert(ok);
    }
    assert(c.count == 1 && c.last_len == 20);
    assert(src.pulls == 2); // the fill, and the one that finds the end
}

static void test_stream_takes_a_header_only_file_and_both_byte_orders(void) {
    CountedSrc src = {.data = k_gh, .len = sizeof(k_gh)};
    Collector c = {0};
    {
        const bool ok = wc_pcap_stream(pull_counted, &src, collect, &c);
        assert(ok);
    }
    assert(c.count == 0);

    for(int order = 0; order < 2; order++) {
        static uint8_t buf[24 + 16 + 4096];
        size_t n = build(buf, order == 0, 105, 4096, 4096);
        CountedSrc one = {.data = buf, .len = n};
        c = (Collector){0};
        {
            const bool ok = wc_pcap_stream(pull_counted, &one, collect, &c);
            assert(ok);
        }
        assert(c.count == 1 && c.last_len == 4096);
        n = build(buf, order == 0, 127, 20, 20);
        CountedSrc other = {.data = buf, .len = n};
        {
            const bool ok = wc_pcap_stream(pull_counted, &other, collect, &c);
            assert(!ok);
        }
    }
}

static void test_stream_drops_a_record_the_file_cannot_supply(void) {
    static uint8_t buf[24 + 16 + 100];
    size_t n = build(buf, true, 105, 100, 100);
    CountedSrc src = {.data = buf, .len = n - 40};
    Collector c = {0};
    {
        const bool ok = wc_pcap_stream(pull_counted, &src, collect, &c);
        assert(ok);
    }
    assert(c.count == 0);

    n = build(buf, true, 105, 4097, 0);
    CountedSrc huge = {.data = buf, .len = n};
    {
        const bool ok = wc_pcap_stream(pull_counted, &huge, collect, &c);
        assert(ok);
    }
    assert(c.count == 0);
}

int main(void) {
    test_reads_records();
    test_rejects_bad();
    test_stream_matches_whole_buffer();
    test_both_byte_orders_read_the_same_records();
    test_a_header_alone_and_a_zero_length_record_are_valid();
    test_trailing_bytes_short_of_a_record_header_are_ignored();
    test_the_largest_frame_is_read_and_one_more_is_not();
    test_stream_pulls_once_while_the_records_fit_the_window();
    test_stream_takes_a_header_only_file_and_both_byte_orders();
    test_stream_drops_a_record_the_file_cannot_supply();
    printf("test_pcap_reader: OK\n");
    return 0;
}
