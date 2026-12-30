#include "lora.h"

#include <math.h>
#include <string.h>

#define SF      8
#define N       256 /* chips per symbol */
#define CHIP_US 16
#define T       ((float)LORA_SYMBOL_US)

#define PREAMBLE_MIN 5 /* wrap edges needed to trust the timing */
#define PREAMBLE_MAX 40
#define SEARCH_US    (56 * LORA_SYMBOL_US) /* the sync word must show up by then */
#define EDGE_TOL_US  64.0f

/* ---- walking the pulses ---- */

typedef struct {
    const uint16_t* p;
    size_t count;
    size_t i;
    uint32_t begin, end; /* time span of pulse i */
} Cursor;

/* The capture timer loses 1 us per high/low pair (measured), so give it back on each low. */
static uint32_t pulse_us(uint16_t w) {
    uint32_t d = w & PULSE_MAX;
    return (w & PULSE_LEVEL) || d == PULSE_MAX ? d : d + 1;
}

static void cursor_rewind(Cursor* c) {
    c->i = 0;
    c->begin = 0;
    c->end = c->count ? pulse_us(c->p[0]) : 0;
}

static bool cursor_next(Cursor* c) {
    if(c->i + 1 >= c->count) return false;
    c->i++;
    c->begin = c->end;
    c->end += pulse_us(c->p[c->i]);
    return true;
}

static bool cursor_high(const Cursor* c) {
    return c->p[c->i] & PULSE_LEVEL;
}

/* ---- symbols ---- */

typedef struct {
    Cursor cur;
    uint32_t total_us;
    float t0; /* a symbol boundary in the preamble */
    float period;
    int low; /* chips of a chirp that read low */
} Rx;

/* score[s] = agreement (-256..256) of the window at `start` with symbol s. Returns the best s.
 * A chirp reads as one low and one high stretch, rotated by the symbol value. */
static int demodulate(Rx* rx, float start, int16_t score[N]) {
    int8_t w[N];
    int total = 0;
    Cursor* c = &rx->cur;
    if((float)c->begin > start) cursor_rewind(c);
    for(int n = 0; n < N; n++) {
        uint32_t t = (uint32_t)(start + (float)(n * CHIP_US + CHIP_US / 2));
        while(t >= c->end && cursor_next(c)) {
        }
        w[n] = cursor_high(c) ? 1 : -1;
        total += w[n];
    }
    int low_sum = 0;
    for(int n = 0; n < rx->low; n++)
        low_sum += w[n];
    int best = 0;
    for(int s = 0; s < N; s++) {
        score[s] = (int16_t)(total - 2 * low_sum);
        if(score[s] > score[best]) best = s;
        /* the low stretch of symbol s + 1 starts one chip earlier */
        low_sum += w[N - 1 - s] - w[(rx->low - 1 - s + N) % N];
    }
    return best;
}

#define EDGE_BONUS 8 /* weight of the exact wrap edge against the 256-chip agreement */
#define EDGE_MIN   160 /* agreement needed to believe a wrap edge near the expected place */
#define CLEAN      236 /* agreement of an undisturbed symbol; only those steer the timing */
#define TRACK      0.1f /* share of the measured timing error corrected per symbol */

/* Demodulate one symbol for decoding and move *start to the next one. The wrap edge is sharp
 * and gives the value to a fraction of a chip, which settles ties between neighbours. */
static void demodulate_fine(Rx* rx, float* start, int16_t score[N]) {
    if((float)rx->cur.begin > *start) cursor_rewind(&rx->cur);
    Cursor c = rx->cur;
    int s = demodulate(rx, *start, score);
    int peak = score[s];
    float wrap = *start + (float)(((N - s) % N) * CHIP_US);
    float off = 1e9f; /* nearest high-to-low edge, relative to the expected place */
    do {
        if(!cursor_high(&c)) continue;
        float d = (float)c.end - wrap;
        if(fabsf(d) < fabsf(off)) off = d;
        if(d > 3 * CHIP_US) break;
    } while(cursor_next(&c));

    float shift = 0;
    if(peak >= EDGE_MIN && s > 8 && s < N - 8 && fabsf(off) < 1.5f * CHIP_US) {
        for(int k = -2; k <= 2; k++) {
            float miss =
                fabsf(off + (float)(k * CHIP_US)) / CHIP_US; /* edge error if s + k is right */
            if(miss < 1.0f) score[s + k] = (int16_t)(peak + (float)EDGE_BONUS * (1.0f - miss));
        }
        if(peak >= CLEAN) {
            shift = off;
            while(shift > CHIP_US / 2)
                shift -= CHIP_US;
            while(shift < -CHIP_US / 2)
                shift += CHIP_US;
        }
    }
    *start += rx->period + TRACK * shift;
}

/* Fit symbol timing to the sharp high-to-low wrap edges of the preamble. */
static bool find_timing(Rx* rx) {
    Cursor* c = &rx->cur;
    for(size_t first = 0; first < 24; first++) {
        /* take the `first`-th falling edge as a guess and follow the chain from there */
        float edge[PREAMBLE_MAX];
        uint8_t idx[PREAMBLE_MAX];
        int hits = 0, k = 0;
        size_t seen = 0;
        float near = 1e9f;
        cursor_rewind(c);
        do {
            if(!cursor_high(c)) continue;
            float t = (float)c->end;
            if(hits == 0) {
                if(seen++ < first) continue;
                edge[0] = t;
                idx[0] = 0;
                hits = 1;
                k = 1;
                continue;
            }
            float expect = edge[hits - 1] + T * (float)(k - idx[hits - 1]);
            if(t > expect + EDGE_TOL_US) {
                if(fabsf(near - expect) <= EDGE_TOL_US) {
                    edge[hits] = near;
                    idx[hits++] = k;
                } else if(k - idx[hits - 1] >= 2) {
                    break; /* two misses: the preamble is over */
                }
                k++;
                near = 1e9f;
                if(hits == PREAMBLE_MAX) break;
                expect += T;
            }
            if(fabsf(t - expect) < fabsf(near - expect)) near = t;
        } while(cursor_next(c));
        if(hits < PREAMBLE_MIN) continue;

        /* straight-line fit; the second round drops outliers */
        float slope = 0, icpt = 0, limit = 1e9f;
        for(int round = 0; round < 3; round++) {
            float n = 0, sx = 0, sy = 0, sxx = 0, sxy = 0;
            for(int i = 0; i < hits; i++) {
                float x = idx[i], y = edge[i] - edge[0] - T * x;
                if(fabsf(y - (slope * x + icpt)) > limit) continue;
                n += 1;
                sx += x;
                sy += y;
                sxx += x * x;
                sxy += x * y;
            }
            float det = n * sxx - sx * sx;
            if(n < PREAMBLE_MIN || det <= 0) break;
            slope = (n * sxy - sx * sy) / det;
            icpt = (sy - slope * sx) / n;
            limit = round ? 8.0f : 20.0f;
        }
        if(fabsf(slope) > 1.0f) slope = 0; /* 250 ppm: not a clock error, a bad fit */
        rx->period = T + slope;
        rx->t0 = edge[0] + icpt;

        /* share of each preamble chirp that reads low */
        int low = 0, chips = 0, last = idx[hits - 1];
        cursor_rewind(c);
        for(int i = 0; i < last * N; i++) {
            uint32_t t = (uint32_t)(rx->t0 + rx->period * (float)i / N + CHIP_US / 2);
            while(t >= c->end && cursor_next(c)) {
            }
            low += !cursor_high(c);
            chips++;
        }
        rx->low = (low * N + chips / 2) / chips;
        return rx->low > N / 4 && rx->low < 3 * N / 4;
    }
    return false;
}

static bool near_symbol(int a, int b) {
    int d = (a - b + N) % N;
    return d <= 3 || d >= N - 3;
}

/* ---- bits ---- */

static int bit(int x, int i) {
    return (x >> i) & 1;
}

static uint8_t codeword(int n, int cr) { /* bit i of the result is sent i-th */
    int d0 = bit(n, 0), d1 = bit(n, 1), d2 = bit(n, 2), d3 = bit(n, 3);
    if(cr == 1) return n | (d0 ^ d1 ^ d2 ^ d3) << 4;
    return n | (d0 ^ d1 ^ d2) << 4 | (d1 ^ d2 ^ d3) << 5 | (d0 ^ d1 ^ d3) << 6 |
           (d0 ^ d2 ^ d3) << 7;
}

typedef struct {
    Rx* rx;
    float next; /* start of the next symbol */
} Stream;

/* Soft-decode one interleaver block into sf_app nibbles. */
static void read_block(Stream* st, int sf_app, int cr, uint8_t* nibbles) {
    int len = 4 + cr;
    int16_t llr[8][SF];
    int16_t score[N];
    for(int i = 0; i < len; i++) {
        demodulate_fine(st->rx, &st->next, score);
        int16_t top[SF][2];
        for(int j = 0; j < sf_app; j++)
            top[j][0] = top[j][1] = -1000;
        for(int s = 0; s < N; s++) {
            int v = (s + N - 1) % N;
            if(sf_app < SF) v >>= SF - sf_app;
            v ^= v >> 1;
            for(int j = 0; j < sf_app; j++) {
                int16_t* m = &top[j][bit(v, sf_app - 1 - j)];
                if(score[s] > *m) *m = score[s];
            }
        }
        for(int j = 0; j < sf_app; j++)
            llr[i][j] = top[j][1] - top[j][0];
    }
    for(int k = 0; k < sf_app; k++) {
        int best = -100000;
        for(int n = 0; n < 16; n++) {
            uint8_t cw = codeword(n, cr);
            int sum = 0;
            for(int i = 0; i < len; i++) {
                int l = llr[i][(i - k - 1 + 2 * sf_app) % sf_app];
                sum += bit(cw, i) ? l : -l;
            }
            if(sum > best) {
                best = sum;
                nibbles[k] = n;
            }
        }
    }
}

static bool header_ok(const uint8_t* h) {
    int a = h[0], b = h[1], c = h[2];
    int c4 = bit(a, 3) ^ bit(a, 2) ^ bit(a, 1) ^ bit(a, 0);
    int c3 = bit(a, 3) ^ bit(b, 3) ^ bit(b, 2) ^ bit(b, 1) ^ bit(c, 0);
    int c2 = bit(a, 2) ^ bit(b, 3) ^ bit(b, 0) ^ bit(c, 3) ^ bit(c, 1);
    int c1 = bit(a, 1) ^ bit(b, 2) ^ bit(b, 0) ^ bit(c, 2) ^ bit(c, 1) ^ bit(c, 0);
    int c0 = bit(a, 0) ^ bit(b, 1) ^ bit(c, 3) ^ bit(c, 2) ^ bit(c, 1) ^ bit(c, 0);
    return (h[3] & 1) == c4 && h[4] == (c3 << 3 | c2 << 2 | c1 << 1 | c0);
}

static uint16_t crc16(const uint8_t* p, size_t n) {
    uint16_t crc = 0;
    while(n--) {
        crc ^= (uint16_t)(*p++ << 8);
        for(int i = 0; i < 8; i++)
            crc = crc & 0x8000 ? (uint16_t)(crc << 1) ^ 0x1021 : crc << 1;
    }
    return crc;
}

static LoraStatus decode_at(Rx* rx, float start, LoraPacket* out) {
    Stream st = {.rx = rx, .next = start};
    uint8_t nib[SF];
    float end = start + 8 * rx->period;
    if(end > (float)rx->total_us) {
        out->need_us = (uint32_t)end + 1;
        return LoraNeedMore;
    }
    read_block(&st, SF - 2, 4, nib);
    if(!header_ok(nib)) return LoraNone;
    int len = nib[0] << 4 | nib[1], cr = nib[2] >> 1;
    bool has_crc = nib[2] & 1;
    /* MeshCore always sends a CRC; without one there is no way to tell good from bad */
    if(cr < 1 || cr > 4 || len < 3 || !has_crc) return LoraNone;

    int need = 2 * (len + 2), have = 1; /* the header block carries one payload nibble */
    int blocks = (need - have + SF - 1) / SF;
    end = st.next + (float)(blocks * (4 + cr)) * rx->period;
    if(end > (float)rx->total_us) {
        out->need_us = (uint32_t)end + 1;
        return LoraNeedMore;
    }
    out->len = len;
    out->cr = cr;
    uint8_t crc[2] = {0, 0};
    memset(out->data, 0, sizeof(out->data));
    uint8_t payload[SF] = {nib[5]};
    int got = 1;
    for(int pos = 0; pos < need;) {
        for(int i = 0; i < got && pos < need; i++, pos++) {
            uint8_t* byte = pos / 2 < len ? &out->data[pos / 2] : &crc[pos / 2 - len];
            *byte |= pos & 1 ? payload[i] << 4 : payload[i];
        }
        if(pos < need) read_block(&st, SF, cr, payload);
        got = SF;
    }
    uint8_t lfsr = 0xFF;
    for(int i = 0; i < len; i++) {
        out->data[i] ^= lfsr;
        lfsr = (uint8_t)(lfsr << 1) | (bit(lfsr, 7) ^ bit(lfsr, 5) ^ bit(lfsr, 4) ^ bit(lfsr, 3));
    }
    uint16_t calc = crc16(out->data, len - 2) ^ out->data[len - 1] ^ (out->data[len - 2] << 8);
    return calc == (crc[0] | crc[1] << 8) ? LoraOk : LoraBadCrc;
}

LoraStatus lora_decode(const uint16_t* pulses, size_t count, LoraPacket* out) {
    memset(out, 0, sizeof(LoraPacket));
    Rx rx = {.cur = {.p = pulses, .count = count}};
    if(count < 2) {
        out->need_us = 10 * LORA_SYMBOL_US;
        return LoraNeedMore;
    }
    cursor_rewind(&rx.cur);
    while(cursor_next(&rx.cur)) {
    }
    rx.total_us = rx.cur.end;

    if(find_timing(&rx)) {
        int16_t score[N];
        int prev = -1;
        for(int i = 0; i < 56; i++) {
            float start = rx.t0 + rx.period * (float)i;
            if(start + rx.period > (float)rx.total_us) break;
            int s = demodulate(&rx, start, score);
            if(i && near_symbol(prev, 8) && near_symbol(s, 16)) {
                /* after the second sync symbol: 2.25 downchirps, then data */
                static const int8_t shift_us[] = {0, -6, 6};
                LoraStatus best = LoraNone;
                for(size_t k = 0; k < sizeof(shift_us); k++) {
                    LoraPacket tmp;
                    LoraStatus r = decode_at(&rx, start + 3.25f * rx.period + shift_us[k], &tmp);
                    if(r > best || r == LoraNeedMore) {
                        *out = tmp;
                        best = r;
                    }
                    if(r == LoraNeedMore || r == LoraOk) return r;
                }
                return best;
            }
            prev = s;
        }
    }
    if(rx.total_us >= SEARCH_US) return LoraNone;
    out->need_us = rx.total_us + 8 * LORA_SYMBOL_US;
    return LoraNeedMore;
}
