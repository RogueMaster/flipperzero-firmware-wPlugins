#include "dstar.h"

#include <string.h>

const uint8_t dstar_resync_bytes[3] = {0x55, 0x2D, 0x16};
const uint8_t dstar_end_bytes[6] = {0x55, 0x55, 0x55, 0x55, 0xC8, 0x7A};
const uint8_t dstar_slow_scrambler[3] = {0x70, 0x4F, 0x93};
// AMBE silence, then filler slow data 66 66 66 scrambled (16 29 F5).
const uint8_t dstar_silence_frame[12] =
    {0x9E, 0x8D, 0x32, 0x88, 0x26, 0x1A, 0x3F, 0x61, 0xE8, 0x16, 0x29, 0xF5};

uint16_t dstar_crc(const uint8_t* data, size_t len) {
    uint16_t crc = 0xFFFF;
    for(size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for(int b = 0; b < 8; b++)
            crc = (crc & 1) ? (uint16_t)((crc >> 1) ^ 0x8408) : (uint16_t)(crc >> 1);
    }
    return (uint16_t)~crc;
}

bool dstar_header_crc_ok(const uint8_t h[DSTAR_HEADER_LEN]) {
    uint16_t crc = dstar_crc(h, DSTAR_HEADER_LEN - 2);
    return h[39] == (uint8_t)(crc & 0xFF) && h[40] == (uint8_t)(crc >> 8);
}

void dstar_header_set_crc(uint8_t h[DSTAR_HEADER_LEN]) {
    uint16_t crc = dstar_crc(h, DSTAR_HEADER_LEN - 2);
    h[39] = (uint8_t)(crc & 0xFF);
    h[40] = (uint8_t)(crc >> 8);
}

// 660 scrambler bits, packed LSB first. Built on first use.
static uint8_t scrambler[(DSTAR_HEADER_CODED + 7) / 8];
static bool scrambler_ready;

static void scrambler_init(void) {
    uint8_t r = 0x7F; // bit 0 = first stage ... bit 6 = seventh
    memset(scrambler, 0, sizeof(scrambler));
    for(unsigned i = 0; i < DSTAR_HEADER_CODED; i++) {
        uint8_t b = ((r >> 3) ^ (r >> 6)) & 1;
        if(b) scrambler[i >> 3] |= (uint8_t)(1u << (i & 7));
        r = (uint8_t)(((r << 1) | b) & 0x7F);
    }
    scrambler_ready = true;
}

uint8_t dstar_scrambler_bit(unsigned i) {
    if(!scrambler_ready) scrambler_init();
    return (scrambler[i >> 3] >> (i & 7)) & 1;
}

// interleave(t) = index of the coded bit sent t-th: the 660 coded bits fill
// 24-row columns top to bottom (rows 0-11 hold 28 columns, rows 12-23 hold 27)
// and go out row by row.
static inline unsigned interleave(unsigned t) {
    unsigned row, col;
    if(t < 336) {
        row = t / 28;
        col = t % 28;
    } else {
        row = 12 + (t - 336) / 27;
        col = (t - 336) % 27;
    }
    return row + 24 * col;
}

#define STEPS 330u // 328 data bits + 2 tail bits

void dstar_header_encode(const uint8_t h[DSTAR_HEADER_LEN], uint8_t out[DSTAR_HEADER_CODED]) {
    uint8_t c[DSTAR_HEADER_CODED];
    unsigned x1 = 0, x2 = 0;
    for(unsigned k = 0; k < STEPS; k++) {
        unsigned u = k < DSTAR_HEADER_LEN * 8 ? (h[k >> 3] >> (k & 7)) & 1 : 0;
        c[2 * k] = (uint8_t)(u ^ x1 ^ x2); // G1 = 1 + D + D^2
        c[2 * k + 1] = (uint8_t)(u ^ x2); // G2 = 1 + D^2
        x2 = x1;
        x1 = u;
    }
    for(unsigned t = 0; t < DSTAR_HEADER_CODED; t++)
        out[t] = c[interleave(t)] ^ dstar_scrambler_bit(t);
}

unsigned dstar_header_decode(const uint8_t in[DSTAR_HEADER_CODED], uint8_t h[DSTAR_HEADER_LEN]) {
    uint8_t c[DSTAR_HEADER_CODED];
    for(unsigned t = 0; t < DSTAR_HEADER_CODED; t++)
        c[interleave(t)] = (in[t] & 1) ^ dstar_scrambler_bit(t);

    // Hard-decision Viterbi. State = (x1 << 1) | x2, x1 the newest input.
    // choice[k] bit ns = x2 of the survivor's predecessor for next state ns.
    static const uint16_t INF = 0x7FFF;
    uint16_t metric[4] = {0, INF, INF, INF};
    uint8_t choice[STEPS];
    for(unsigned k = 0; k < STEPS; k++) {
        unsigned a = c[2 * k], b = c[2 * k + 1];
        uint16_t next[4] = {INF, INF, INF, INF};
        uint8_t ch = 0;
        for(unsigned ns = 0; ns < 4; ns++) {
            unsigned u = ns >> 1, x1 = ns & 1;
            for(unsigned x2 = 0; x2 < 2; x2++) {
                unsigned st = (x1 << 1) | x2;
                if(metric[st] >= INF) continue;
                unsigned o1 = u ^ x1 ^ x2, o2 = u ^ x2;
                uint16_t m = (uint16_t)(metric[st] + (o1 != a) + (o2 != b));
                if(m < next[ns]) {
                    next[ns] = m;
                    if(x2)
                        ch |= (uint8_t)(1u << ns);
                    else
                        ch &= (uint8_t) ~(1u << ns);
                }
            }
        }
        choice[k] = ch;
        memcpy(metric, next, sizeof(metric));
    }
    // The tail returns the encoder to state 0.
    memset(h, 0, DSTAR_HEADER_LEN);
    unsigned st = 0;
    for(int k = (int)STEPS - 1; k >= 0; k--) {
        unsigned u = st >> 1;
        if((unsigned)k < DSTAR_HEADER_LEN * 8 && u) h[k >> 3] |= (uint8_t)(1u << (k & 7));
        unsigned x2 = (choice[k] >> st) & 1;
        st = ((st & 1) << 1) | x2;
    }
    return metric[0];
}

static void put_call(uint8_t* dst, const char* s, size_t n) {
    size_t i = 0;
    if(s)
        for(; i < n && s[i]; i++)
            dst[i] = (uint8_t)s[i];
    for(; i < n; i++)
        dst[i] = ' ';
}

void dstar_header_build(
    uint8_t h[DSTAR_HEADER_LEN],
    uint8_t flag1,
    const char* rpt2,
    const char* rpt1,
    const char* ur,
    const char* my,
    const char* suffix) {
    memset(h, 0, DSTAR_HEADER_LEN);
    h[0] = flag1;
    put_call(h + 3, rpt2, 8);
    put_call(h + 11, rpt1, 8);
    put_call(h + 19, ur, 8);
    put_call(h + 27, my, 8);
    put_call(h + 35, suffix, 4);
    dstar_header_set_crc(h);
}
