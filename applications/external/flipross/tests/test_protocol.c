// Host tests of the decoder. All IDs are invented.
#include "../meross_protocol.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(x)                                        \
    do {                                                \
        if(!(x)) {                                      \
            printf("FAIL line %d: %s\n", __LINE__, #x); \
            exit(1);                                    \
        }                                               \
    } while(0)

static size_t
    build(uint8_t* f, uint32_t dst, uint32_t src, uint8_t type, const uint8_t* p, size_t n) {
    size_t total = 20 + n;
    memset(f, 0, total);
    f[0] = f[16] = (uint8_t)(total - 2);
    f[1] = 0x33;
    for(int i = 0; i < 4; i++)
        f[2 + i] = (uint8_t)(dst >> (24 - 8 * i)), f[6 + i] = (uint8_t)(src >> (24 - 8 * i));
    f[17] = type;
    f[18] = 0x0F;
    memcpy(f + 19, p, n);
    f[total - 1] = meross_crc8(f, total - 1);
    return total;
}

// Sends preamble, sync and frame as level periods, with the bit length in nanoseconds
static int
    send(MerossDecoder* d, const uint8_t* f, size_t n, int preamble, uint32_t bit_ns, MerossMsg* m) {
    uint8_t bits[2048];
    size_t k = 0;
    for(int i = 0; i < preamble; i++)
        bits[k++] = !(i & 1);
    for(int i = 15; i >= 0; i--)
        bits[k++] = 0x2DD4 >> i & 1;
    for(size_t i = 0; i < n * 8; i++)
        bits[k++] = f[i / 8] >> (7 - i % 8) & 1;
    bits[k] = !bits[k - 1]; // the edge that ends the last period
    int got = 0;
    for(size_t i = 0, j; i < k; i = j) {
        for(j = i; j < k && bits[j] == bits[i]; j++) {
        }
        got += meross_feed(d, bits[i], (uint32_t)((j - i) * bit_ns / 1000), m);
    }
    return got;
}

int main(void) {
    const uint8_t wet[] = {0xD6, 0xD4, 0x79, 0x82, 0xAD, 0x7D, 0xAE}, ack[] = {0xCD};
    uint8_t dry[7], other[] = {0x01, 0xD4, 0x11, 0x22}, f[64];
    memcpy(dry, wet, 7);
    dry[1] = 0xD5;
    MerossDecoder d = {0};
    MerossMsg m;
    CHECK(meross_crc8((const uint8_t*)"123456789", 9) == 0xF4); // published check value

    size_t n = build(f, 0xA0000001, 0x10200001, MerossTypeReport, wet, 7);
    CHECK(n == 27);
    CHECK(send(&d, f, n, 140, 104167, &m) == 1);
    CHECK(
        m.dst == 0xA0000001 && m.src == 0x10200001 && m.payload_len == 7 &&
        !memcmp(m.payload, wet, 7));
    CHECK(m.frame_len == n && !memcmp(m.frame, f, n));
    CHECK(meross_buzzer(&m) == 1 && meross_level(&m) == 27);
    CHECK(meross_state(&m) == 1 && meross_kind(&m) == MerossKindLeak);
    CHECK(send(&d, f, n, 80, 103600, &m) == 1); // bit rate slightly off
    CHECK(send(&d, f, n, 80, 104700, &m) == 1);

    n = build(f, 0xA0000001, 0x10200001, MerossTypeReport, dry, 7);
    CHECK(send(&d, f, n, 140, 104167, &m) == 1 && meross_state(&m) == 0);
    dry[6] = 0xAF;
    n = build(f, 0xA0000001, 0x10200001, MerossTypeReport, dry, 7);
    CHECK(send(&d, f, n, 140, 104167, &m) == 1 && meross_buzzer(&m) == 0);
    n = build(f, 0x10200001, 0xA0000001, MerossTypeAck, ack, 1);
    CHECK(n == 21 && send(&d, f, n, 80, 104167, &m) == 1);
    CHECK(meross_kind(&m) == MerossKindHub && meross_state(&m) == -1);
    CHECK(meross_buzzer(&m) == 1 && meross_level(&m) == -1);
    n = build(f, 0xA0000001, 0x10200002, MerossTypeReport, other, 4);
    CHECK(send(&d, f, n, 80, 104167, &m) == 1 && meross_kind(&m) == MerossKindSensor);

    n = build(f, 0xA0000001, 0x10200001, MerossTypeReport, wet, 7);
    f[7] ^= 0x10; // a damaged message is rejected, but counted
    uint32_t damaged = d.damaged;
    CHECK(send(&d, f, n, 80, 104167, &m) == 0 && d.damaged == damaged + 1 && d.buf[0] + 2u == n);
    f[7] ^= 0x10;
    CHECK(send(&d, f, n, 80, 104167, &m) == 1 && d.damaged == damaged + 1);
    for(size_t i = 0; i < n * 8; i++) { // every single-bit error is rejected
        f[i / 8] ^= 0x80 >> (i % 8);
        meross_decoder_reset(&d);
        CHECK(send(&d, f, n, 80, 104167, &m) == 0);
        f[i / 8] ^= 0x80 >> (i % 8);
    }
    meross_decoder_reset(&d);
    srand(1); // random edges must neither crash nor decode
    for(int i = 0; i < 2000000; i++)
        CHECK(!meross_feed(&d, i & 1, (uint32_t)rand() % 900, &m));
    meross_decoder_reset(&d);
    CHECK(send(&d, f, n, 80, 104167, &m) == 1);
    // The test frames of docs/protocol.md
    static const uint8_t doc[6][MEROSS_MAX_FRAME] = {
        {0x19, 0x33, 0xe9, 0x00, 0x00, 0x01, 0x10, 0x20, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00,
         0x00, 0x00, 0x19, 0x64, 0x0f, 0xd6, 0xd4, 0x79, 0x82, 0xad, 0x7d, 0xae, 0x11},
        {0x19, 0x33, 0xe9, 0x00, 0x00, 0x01, 0x10, 0x20, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00,
         0x00, 0x00, 0x19, 0x64, 0x0f, 0xd6, 0xd5, 0x79, 0x82, 0xad, 0x7d, 0xae, 0x38},
        {0x13, 0x33, 0x10, 0x20, 0x00, 0x01, 0xe9, 0x00, 0x00, 0x01, 0x00,
         0x00, 0x00, 0x00, 0x00, 0x00, 0x13, 0x65, 0x0f, 0xcd, 0x2d},
        {0x15, 0x33, 0xff, 0xff, 0xff, 0xff, 0x10, 0x20, 0x00, 0x01, 0x00, 0x00,
         0x00, 0x00, 0x00, 0x00, 0x15, 0x66, 0x0f, 0xcd, 0xd7, 0x7d, 0x93},
        {0x13, 0x33, 0x10, 0x20, 0x00, 0x01, 0xe9, 0x00, 0x00, 0x01, 0x00,
         0x00, 0x00, 0x00, 0x00, 0x00, 0x13, 0x67, 0x0d, 0xcc, 0xd6},
        {0x13, 0x33, 0x10, 0x20, 0x00, 0x01, 0xe9, 0x00, 0x00, 0x01, 0x00,
         0x00, 0x00, 0x00, 0x00, 0x00, 0x13, 0x65, 0x0e, 0xcd, 0x38},
    };
    static const int states[] = {1, 0, -1, -1, -1, -1};
    static const int buzzers[] = {1, 1, 1, -1, -1, 0};
    for(int i = 0; i < 6; i++)
        CHECK(
            send(&d, doc[i], doc[i][0] + 2u, 80, 104167, &m) == 1 &&
            meross_state(&m) == states[i] && meross_buzzer(&m) == buzzers[i]);
    printf("ok\n");
}
