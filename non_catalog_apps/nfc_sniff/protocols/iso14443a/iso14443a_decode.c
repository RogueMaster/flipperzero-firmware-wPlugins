/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "sniff_packed_decode.h"
#include <limits.h>
#include <string.h>

/* ISO 14443A live decoder at 106 kbit/s: from samples to messages. */

/* FBT debug FAPs default to -Og. The decoder has to keep up with live traffic,
 * so it is always optimized. */
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("O3")
/* Search setup and finalization are not per-sample work:
 * build them for size and leave the RAM to the capture ring. */
#define SNIFF_COLD __attribute__((noinline, optimize("Os")))
#else
#define SNIFF_COLD
#endif

/* Native sample geometry in Q16. A full-frame grid is never rounded to an
 * integer number of samples/bit. Raw timestamps remain on the 2 MHz grid. */
#define NATIVE_ETU   ((uint32_t)((2000000ULL * 128U * 65536U + 6780000U) / 13560000U))
#define NATIVE_GAP   66U
#define NATIVE_MAP   (SNIFF_LONG_FRAME_BYTES / 8U)
#define NATIVE_SLOT  (SNIFF_LONG_FRAME_BYTES + NATIVE_MAP)
#define LIVE_HISTORY 512U /* bytes of packed history kept by the live decoder */

static const uint8_t counts[16] = {0, 1, 1, 2, 1, 2, 2, 3, 1, 2, 2, 3, 2, 3, 3, 4};
static unsigned pop8(uint8_t v) {
    return counts[v & 15U] + counts[v >> 4];
}

typedef struct {
    const uint8_t* data;
    uint32_t samples;
    uint32_t mask, offset;
} NativeInput;

static bool level(const NativeInput* in, uint32_t at) {
    return (in->data[((at + in->offset) >> 3) & in->mask] & (0x80U >> (at & 7U))) != 0;
}

/* At most two/three packed-byte loads for the native half-bit windows. Also
 * used for region duty, with aligned full-byte runs. Never reads an end pad. */
static uint32_t ones(const NativeInput* in, uint32_t first, uint32_t end) {
    uint32_t total = 0;
    while(first < end) {
        /* Whole words of the live ring; its length is a multiple of four. */
        if(in->mask != UINT32_MAX && !((first + in->offset) & 31U) && end - first >= 32U) {
            uint32_t v;
            memcpy(&v, in->data + (((first + in->offset) >> 3) & in->mask), sizeof(v));
            v -= (v >> 1) & 0x55555555U;
            v = (v & 0x33333333U) + ((v >> 2) & 0x33333333U);
            total += (((v + (v >> 4)) & 0x0F0F0F0FU) * 0x01010101U) >> 24;
            first += 32U;
            continue;
        }
        unsigned bit = first & 7U;
        unsigned n = end - first < 8U - bit ? end - first : 8U - bit;
        uint8_t mask = (uint8_t)((0xFFU >> bit) & (0xFFU << (8U - bit - n)));
        total += pop8(in->data[((first + in->offset) >> 3) & in->mask] & mask);
        first += n;
    }
    return total;
}

/* 32 chronological samples starting at a packed byte, first sample in bit 31. */
static inline uint32_t be32(const uint8_t* p) {
    uint32_t v;
    memcpy(&v, p, sizeof(v));
    return __builtin_bswap32(v);
}

/* At least 25 valid samples from 'at' in the top bits; samples past the end of
 * the input are not meaningful and the caller must not use them. The live ring
 * mirrors its first four bytes past the end; linear input never overreads. */
static inline uint32_t window(const NativeInput* in, uint32_t at) {
    const uint32_t byte = ((at + in->offset) >> 3) & in->mask;
    if(in->mask == UINT32_MAX && byte + 4U > in->samples / 8U) {
        uint32_t v = 0;
        for(unsigned k = 0; k < 4U; k++)
            v = v << 8 | (byte + k < in->samples / 8U ? in->data[byte + k] : 0U);
        return v << (at & 7U);
    }
    return be32(in->data + byte) << (at & 7U);
}

/* Two independent population counts of fields up to 15 bits wide. */
static inline uint32_t pop_pair(uint32_t first, uint32_t second) {
    uint32_t v = first | second << 16;
    v -= (v >> 1) & 0x55555555U;
    v = (v & 0x33333333U) + ((v >> 2) & 0x33333333U);
    v = (v + (v >> 4)) & 0x0F0F0F0FU;
    return (v + (v >> 8)) & 0x001F001FU;
}

static uint32_t activity(const NativeInput* in, uint32_t a, uint32_t b, bool idle) {
    const uint32_t n = ones(in, a, b);
    return idle ? b - a - n : n;
}

typedef struct {
    uint8_t* data;
    uint8_t* parity;
    uint16_t size, bits, bad;
    uint16_t pack;
    uint8_t remaining;
    uint8_t short_bits;
    uint32_t symbols, ambiguous;
    uint32_t margin;
    uint16_t weak; /* card trials only: bits whose halves hardly differ */
    bool partial, limited;
    bool abandoned; /* trial stopped early, nothing in it may be used */
} NativeFrame;

static void frame_init(NativeFrame* f, uint8_t* work) {
    memset(f, 0, sizeof(*f));
    f->data = work;
    f->parity = work + SNIFF_LONG_FRAME_BYTES;
    f->remaining = 9;
    f->parity[0] = 0;
}

static bool put_bit(NativeFrame* f, bool bit) {
    if(f->symbols < 7U) f->short_bits |= (unsigned)bit << f->symbols;
    f->symbols++;
    f->pack = (f->pack >> 1) | ((uint16_t)bit << 8);
    if(--f->remaining) return true;
    if(f->size == SNIFF_LONG_FRAME_BYTES) {
        f->limited = f->partial = true;
        return false;
    }
    if(!(f->size & 7U)) f->parity[f->size / 8U] = 0;
    f->data[f->size] = f->pack;
    if(!((pop8((uint8_t)f->pack) + (f->pack >> 8)) & 1U)) {
        f->parity[f->size / 8U] |= 1U << (f->size & 7U);
        f->bad++;
    }
    f->size++;
    f->remaining = 9;
    f->pack = 0;
    return true;
}

static void frame_finish(NativeFrame* f, bool card) {
    if(!f->size && f->symbols) {
        const unsigned bits = card && f->symbols == 4U                      ? 4U :
                              !card && f->symbols >= 7U && f->symbols <= 8U ? 7U :
                              f->symbols < 8U                               ? f->symbols :
                                                                              0U;
        if(bits) {
            f->size = 1;
            f->bits = bits;
            f->data[0] = f->short_bits & ((1U << bits) - 1U);
            f->partial |= bits != (card ? 4U : 7U);
        }
        return;
    }
    f->bits = f->size * 8U;
    /* One residual reader EOF symbol is not received payload. */
    f->partial |= f->symbols % 9U > (card ? 0U : 1U);
}

#define ACTIVITY_MAX  284U
#define ACTIVITY_WEAK 30U
/* Row: lowest bit of the half's width, 10 or 9 samples. Sixteen columns keep
 * the index a shift. */
static const uint16_t half_activity[2][16] = {
    {0, 25, 51, 76, 102, 128, 153, 179, 204, 230, 256},
    {0, 28, 56, 85, 113, 142, 170, 199, 227, 256, ACTIVITY_MAX},
};

static uint32_t normalized_activity(uint32_t active, uint32_t width) {
    if(width == 9U || width == 10U) return half_activity[width & 1U][active];
    return active * 256U / width;
}

#define PREFIX_SYMBOLS 72U /* eight bytes with parity, after SOF */

/* After about 13 quiet samples the receiver output can drop to its other level
 * by itself, before the card modulates again. That happens in the first half of
 * a 0 that follows a 1, and looks as busy as modulation if only the level is
 * counted. It is one step and then flat, while the half after it toggles; a
 * real 1 is followed by a quiet half. On a grid that is about five samples
 * early, a 1 that starts flat looks similar, but then modulation stops well
 * before the bit ends: a real 0 is still busy in its last four samples.
 * Both halves right-aligned, active = 1. Callers ask only when both halves
 * are busy: a stray sample or two cannot tip a bit. */
static __attribute__((noinline)) bool
    card_settles(uint32_t first, uint32_t second, uint32_t first_width, uint32_t second_width) {
    if(!first || (first & (first + 1U)) || first >> (first_width - 1U)) return false;
    const uint32_t toggles = (second ^ (second >> 1)) & ((1U << (second_width - 1U)) - 1U);
    return (toggles & (toggles - 1U)) && (second & 15U);
}

typedef struct {
    uint32_t whole, fraction; /* sample position of the next symbol, Q16 */
} CardGrid;

/* Set bits in a half of up to ten samples. 1 KiB, but it replaces a dozen
 * instructions per received bit in the busiest loop. */
#define POP2(n)  (n), (n) + 1U, (n) + 1U, (n) + 2U
#define POP4(n)  POP2(n), POP2((n) + 1U), POP2((n) + 1U), POP2((n) + 2U)
#define POP6(n)  POP4(n), POP4((n) + 1U), POP4((n) + 1U), POP4((n) + 2U)
#define POP8(n)  POP6(n), POP6((n) + 1U), POP6((n) + 1U), POP6((n) + 2U)
#define POP10(n) POP8(n), POP8((n) + 1U), POP8((n) + 1U), POP8((n) + 2U)
static const uint8_t half_ones[1024] = {POP10(0U)};

/* Shared inner loop for ring-buffered card symbols: one 32-sample load per bit,
 * both half-bit activities from a table, onset from CLZ. Decisions and timing
 * updates are exactly those of card_trial/live_card_drain. It stops before a
 * weak symbol, at 'bound' or after 'most' symbols; callers finish with the
 * general loop. Requires SOF and one more symbol already decoded. A half is
 * always 9 or 10 samples wide at any searched rate. */
static inline __attribute__((always_inline)) uint32_t card_symbols(
    const NativeInput* in,
    bool idle,
    uint32_t step,
    CardGrid* grid,
    uint32_t bound,
    uint32_t most,
    bool search,
    uint32_t contrast,
    NativeFrame* f) {
    const uint8_t* const history = in->data;
    const uint32_t half = step / 2U;
    const int32_t quarter = step / 4U;
    const uint32_t invert = idle ? UINT32_MAX : 0U;
    const uint32_t from = grid->whole + in->offset, end = bound + in->offset;
    uint32_t at = from, fraction = grid->fraction, left = most;
    uint32_t pack = f->pack, remaining = f->remaining, margin = 0;
    if(grid->whole >= bound) return 0;
    while(at < end && left) {
        const uint32_t w = (be32(history + ((at >> 3) & (LIVE_HISTORY - 1U))) << (at & 7U)) ^
                           invert;
        const uint32_t a = fraction != 0U;
        const uint32_t b = (fraction + half + 65535U) >> 16;
        const uint32_t c = (fraction + step + 65535U) >> 16;
        const uint32_t from_a = w << a;
        uint32_t from_b = w << b;
        const uint32_t first_half = from_a >> (32U - (b - a));
        const uint32_t second_half = from_b >> (32U - (c - b));
        uint32_t x = half_ones[first_half];
        const uint32_t y = half_ones[second_half];
        if(__builtin_expect(x > 2U && y > 1U, 0) &&
           card_settles(first_half, second_half, b - a, c - b)) {
            /* The drop hides where modulation starts. An onset this late is
             * out of tracking range below, so it corrects nothing. */
            x = 0;
            from_b = 1U;
        }
        if((x | y) < 2U) break;
        const int32_t d =
            (int32_t)half_activity[(b - a) & 1U][x] - (int32_t)half_activity[(c - b) & 1U][y];
        if(!d) f->ambiguous++;
        if(search) {
            const uint32_t size = d < 0 ? -d : d;
            margin += size;
            if(size < ACTIVITY_WEAK) f->weak++;
        }
        left--;
        pack >>= 1;
        /* The chosen half is active, so its first active sample exists. */
        int32_t error;
        if(d > 0) {
            pack |= 256U;
            error = (int32_t)((a + __builtin_clz(from_a) - 1U) << 16) - (int32_t)fraction;
        } else
            error = (int32_t)((b + __builtin_clz(from_b) - 1U) << 16) - (int32_t)(fraction + half);
        if(!--remaining) {
            if(f->size == SNIFF_LONG_FRAME_BYTES) {
                f->limited = f->partial = true;
                break;
            }
            const uint32_t byte = f->size++;
            if(!(byte & 7U)) f->parity[byte / 8U] = 0;
            f->data[byte] = pack;
            const uint32_t odd = half_ones[pack & 255U] + (pack >> 8);
            pack = 0;
            remaining = 9;
            if(!(odd & 1U)) {
                f->parity[byte / 8U] |= 1U << (byte & 7U);
                f->bad++;
            }
            /* Even perfect remaining symbols could not reach the average any
             * more, for this or any shorter frame length. */
            if(contrast) {
                const uint32_t done = f->symbols + most - left;
                if(done < PREFIX_SYMBOLS &&
                   f->margin + margin + (PREFIX_SYMBOLS - done) * ACTIVITY_MAX <
                       contrast * PREFIX_SYMBOLS) {
                    f->abandoned = true;
                    break;
                }
            }
        }
        uint32_t next = fraction + step;
        if(error > -quarter && error < quarter) next += error / 8;
        at += next >> 16;
        fraction = next & 65535U;
    }
    grid->whole += at - from;
    grid->fraction = fraction;
    f->margin += margin;
    f->symbols += most - left;
    /* As put_bit() collects them: the first bits of a frame under a byte. */
    if(f->symbols < 8U) f->short_bits = pack >> (9U - f->symbols);
    f->pack = pack;
    f->remaining = remaining;
    return most - left;
}

/* Returns the position of the symbol after the last one decoded. */
static __attribute__((noinline)) CardGrid card_trial(
    const NativeInput* in,
    uint32_t last,
    bool idle,
    int64_t start,
    uint32_t step,
    uint32_t max_symbols,
    uint32_t contrast, /* abandon when this average is out of reach, zero for never */
    NativeFrame* f) {
    const uint32_t stop = last + NATIVE_GAP < in->samples ? last + NATIVE_GAP : in->samples;
    if(start < 0) return (CardGrid){0};
    uint32_t whole = (uint64_t)start >> 16;
    uint32_t fraction = (uint32_t)start & 65535U;
    for(uint32_t k = 0; k < max_symbols; k++) {
        if(k >= 2U && stop > 21U && last > 21U) {
            CardGrid grid = {whole, fraction};
            const uint32_t bound = stop - 21U < last - 21U ? stop - 21U : last - 21U;
            k += card_symbols(in, idle, step, &grid, bound, max_symbols - k, true, contrast, f);
            whole = grid.whole;
            fraction = grid.fraction;
            if(f->abandoned) {
                f->size = 0;
                return (CardGrid){0};
            }
            if(f->limited || k == max_symbols) break;
        }
        const uint32_t a = whole + ((fraction + 65535U) >> 16);
        const uint32_t b = whole + ((fraction + step / 2U + 65535U) >> 16);
        const uint32_t c = whole + ((fraction + step + 65535U) >> 16);
        if(c > stop || a >= b || b >= c) {
            f->partial = c > in->samples;
            break;
        }
        /* Both halves from one load: a..c spans at most 20 samples from whole. */
        uint32_t w = window(in, whole) ^ (idle ? UINT32_MAX : 0U);
        /* Nothing after the last transition is modulation: the output may only
         * have settled at the other resting level. */
        if(whole + 32U > last) w &= last > whole ? ~(UINT32_MAX >> (last - whole)) : 0U;
        const uint32_t first_half = w << (a - whole) >> (32U - (b - a));
        const uint32_t second_half = w << (b - whole) >> (32U - (c - b));
        const uint32_t pair = pop_pair(first_half, second_half);
        uint32_t x = pair & 31U;
        const uint32_t y = pair >> 16;
        const bool settles = x > 2U && y > 1U &&
                             card_settles(first_half, second_half, b - a, c - b);
        if(settles) x = 0;
        const bool erasure = x < 2U && y < 2U;
        if(erasure) {
            if(a + NATIVE_GAP >= last) break;
            /* A weak symbol in a still-active region is an erasure candidate,
             * not EOF. Keep alignment and expose uncertainty; never repair it. */
        }
        const uint32_t nx = normalized_activity(x, b - a), ny = normalized_activity(y, c - b);
        const bool one = nx > ny;
        if(!k && !one) return (CardGrid){0}; /* SOF's first half must be active. */
        if(k) {
            const uint32_t size = nx > ny ? nx - ny : ny - nx;
            f->ambiguous += erasure || nx == ny;
            f->margin += size;
            f->weak += size < ACTIVITY_WEAK;
            if(!put_bit(f, one)) break;
        }
        int32_t adjust = 0;
        if(k > 1U && !settles) {
            const uint32_t half = fraction + (one ? 0 : step / 2U);
            const uint32_t bits = one ? first_half << (32U - (b - a)) :
                                        second_half << (32U - (c - b));
            const uint32_t on = (one ? a : b) + (bits ? __builtin_clz(bits) : 32U);
            const uint32_t end = one ? b : c;
            if(on < end) {
                const int32_t error = (int32_t)(on - whole) * 65536 - (int32_t)half - 65536;
                if(error > -(int32_t)(step / 4U) && error < (int32_t)(step / 4U))
                    adjust = error / 8;
            }
        }
        if(a > last) break;
        /* Keep the whole sample and Q16 fraction separate. This is exactly
         * the old signed-Q16 update without 64-bit work in the symbol loop. */
        const uint32_t next = fraction + step + adjust;
        whole += next >> 16;
        fraction = next & 65535U;
    }
    frame_finish(f, true);
    return (CardGrid){whole, fraction};
}

static bool better(const NativeFrame* a, const NativeFrame* b) {
    if(!a->size) return false;
    if(!b->size) return true;
    /* Timing/framing selection only. CRC is never used to change received bits. */
    const uint32_t qa = (uint32_t)a->bad * 1024U / a->size;
    const uint32_t qb = (uint32_t)b->bad * 1024U / b->size;
    if(qa != qb) return qa < qb;
    const uint32_t aa = a->ambiguous * 1024U / (a->symbols ? a->symbols : 1U);
    const uint32_t ab = b->ambiguous * 1024U / (b->symbols ? b->symbols : 1U);
    if(aa != ab) return aa < ab;
    if(a->partial != b->partial) return !a->partial;
    const uint32_t ma = a->margin / (a->symbols ? a->symbols : 1U);
    const uint32_t mb = b->margin / (b->symbols ? b->symbols : 1U);
    return ma > mb;
}

typedef struct {
    int16_t half_samples;
    int16_t ppm;
    NativeFrame prefix;
} CardLock;

typedef struct {
    const NativeInput* in;
    uint32_t at, end;
    bool idle;
    bool started;
} PauseScan;

static bool next_pause(PauseScan* scan, uint32_t* center2) {
    if(!scan->started) {
        scan->started = true;
        /* Reader regions use the falling edge as their only reference. When the
         * output rests high, the first transition already is that edge. When it
         * rests low it first rises, a few samples before the first pulse, and
         * the falling edge follows in the run loop below. */
        if(level(scan->in, scan->at) == scan->idle) {
            *center2 = scan->at * 2U - 5U;
            return true;
        }
    }
    while(scan->at <= scan->end) {
        const uint32_t a = scan->at;
        const bool v = level(scan->in, a);
        /* Skip the run in one step per 24 samples instead of one per sample. */
        for(;;) {
            const uint32_t other = window(scan->in, scan->at) ^ (v ? UINT32_MAX : 0U);
            const uint32_t n = other >> 8 ? (uint32_t)__builtin_clz(other) : 24U;
            scan->at += n;
            if(n < 24U) break;
            if(scan->at > scan->end) break;
        }
        if(scan->at > scan->end + 1U) scan->at = scan->end + 1U;
        if(v != scan->idle && scan->at <= scan->end + 1U && scan->at - a >= 3U &&
           scan->at - a <= 2U * NATIVE_ETU / 65536U) {
            /* Receiver pulse broadening moves the leading edge. Anchor to the
             * trailing edge minus half a nominal five-sample pause. */
            *center2 = scan->at * 2U - 5U;
            return true;
        }
    }
    return false;
}

/* Exact n / d for n below 2^43 and d below 2^21, in two 32-bit steps: a 64-bit
 * division would link a 700 byte helper and take longer. */
static uint32_t divide(uint64_t n, uint32_t d) {
    const uint32_t high = n >> 11;
    return ((high / d) << 11) + ((high % d) << 11 | ((uint32_t)n & 2047U)) / d;
}

/* Genuine parity errors or uncertain timing get the full search instead. CRC
 * never selects or repairs received bits. Partial short requests keep their
 * partial flag; this does not infer a missing SOF or payload bit. */
static bool reader_certain(const NativeFrame* f, bool prefix) {
    return f->size && !f->ambiguous && !f->limited && (prefix || !f->partial || f->symbols < 9U);
}

/* A whole request ends with a logic 0, which gives a pulse only after another
 * 0. So a spare symbol after the last bit must be a 0, and without one the
 * last bit is a 1. One extra or lost bit always breaks this, whatever the
 * parity says. */
static bool reader_framed(const NativeFrame* f) {
    if(!f->size) return false;
    if(f->symbols < 9U)
        return (f->symbols == 7U) == ((f->short_bits >> (f->symbols - 1U) & 1U) != 0U);
    const unsigned spare = f->symbols % 9U, last = f->size - 1U;
    if(spare) return spare == 1U && !(f->pack >> 8 & 1U);
    const bool marked = f->parity[last / 8U] >> (last & 7U) & 1U;
    return ((pop8(f->data[last]) & 1U) == 0U) != marked;
}

static bool reader_clean(const NativeFrame* f, bool prefix) {
    return reader_certain(f, prefix) && !f->bad;
}

/* Streaming backend. Only a small packed history and the current decoded frame
 * survive a feed. A long frame never needs its complete waveform in RAM. */
#define LIVE_ACQUIRE 1536U
#define LIVE_INPUT   512U

struct SniffPackedStream {
    uint8_t payload[NATIVE_SLOT];
    uint8_t history[LIVE_HISTORY + 4U]; /* first four bytes mirrored past the end */
    uint8_t input[LIVE_INPUT];
    SniffLog* log;
    SniffNativeStats* stats;
    NativeInput in;
    NativeFrame frame;
    uint64_t bytes, origin;
    uint32_t first, last, edges, dense, last_global;
    uint32_t whole, fraction, step, card_symbol;
    uint32_t reader_base, reader_slot, reader_pauses;
    int32_t reader_phase;
    unsigned reader_symbol;
    int32_t card_phase; /* last strong full-search result */
    unsigned card_usual; /* 1-based usual offset accepted last, zero for none */
    bool card_learned; /* card_phase is set */
    bool previous, seeded, active, idle, card, locked, done, failed, dropping;
};

_Static_assert(
    sizeof(SniffPackedStream) <= SNIFF_PACKED_STREAM_WORK_BYTES,
    "Packed live workspace budget");
_Static_assert((LIVE_HISTORY & (LIVE_HISTORY - 1U)) == 0, "History is a power of two");

static uint32_t live_sat(uint64_t n) {
    return n > UINT32_MAX ? UINT32_MAX : (uint32_t)n;
}

/* Timing is judged by the signal, not by parity: encrypted MIFARE Classic frames
 * carry encrypted parity, which looks wrong half the time on a perfect grid.
 * Average half-bit contrast (0-284) of a well placed grid is about 140-215 on
 * retained captures. Misplaced grids can average as much over a frame, but then
 * at least one of their bits is weak. */
#define LIVE_CONTRAST_FIRST  110U /* accept without comparing other grids */
#define LIVE_CONTRAST_BEST   90U /* accept the best of the phase search */
#define LIVE_CONTRAST_PARITY 136U /* enough despite a weak bit if parity agrees */

static uint32_t live_contrast(const NativeFrame* f) {
    return f->symbols ? f->margin / f->symbols : 0U;
}

static bool live_certain(const NativeFrame* f) {
    return f->size && !f->ambiguous && !f->partial && !f->limited;
}

/* Every bit firmly decoded. */
static bool live_strong(const NativeFrame* f, uint32_t contrast) {
    return live_certain(f) && !f->weak && live_contrast(f) >= contrast;
}

/* Good enough to keep after the phase search. */
static bool live_usable(const NativeFrame* f) {
    return live_strong(f, LIVE_CONTRAST_BEST) ||
           (live_certain(f) && (!f->bad || live_contrast(f) >= LIVE_CONTRAST_FIRST));
}

/* More firmly decoded bits win, then the stronger signal. While neither grid is
 * clear, a parity error counts as one more doubtful bit. Never uses the CRC. */
static bool live_better(const NativeFrame* a, const NativeFrame* b) {
    if(!a->size) return false;
    if(!b->size) return true;
    const bool clear = !a->weak && !b->weak;
    const int32_t fa = (int32_t)a->symbols - a->weak - (clear ? 0 : a->bad);
    const int32_t fb = (int32_t)b->symbols - b->weak - (clear ? 0 : b->bad);
    if(fa != fb) return fa > fb;
    if(a->partial != b->partial) return !a->partial;
    return live_contrast(a) > live_contrast(b);
}

SNIFF_COLD static CardGrid
    live_prefix_trial(SniffPackedStream* s, int phase, uint32_t contrast, CardLock* lock) {
    *lock = (CardLock){.half_samples = phase};
    frame_init(&lock->prefix, s->payload);
    const CardGrid next = card_trial(
        &s->in,
        s->last,
        s->idle,
        (int64_t)s->first * 65536 + phase * 32768,
        NATIVE_ETU,
        PREFIX_SYMBOLS + 1U,
        contrast,
        &lock->prefix);
    s->stats->phase_trials++;
    s->stats->card_trials++;
    if(lock->prefix.symbols >= PREFIX_SYMBOLS) lock->prefix.partial = false;
    return next;
}

/* Real replies lock at one of three offsets from the first transition,
 * depending on how the receiver output settles; other setups are learned from
 * the last successful search. Try those first, the last accepted one before the
 * others. Everything else gets the full phase search. '*current' tells whether
 * the payload scratch still holds the returned prefix, '*next' where it ends. */
SNIFF_COLD static CardLock live_card_prefix(SniffPackedStream* s, bool* current, CardGrid* next) {
    static const int8_t usual[] = {-4, -1, -13};
    CardLock lock;
    *current = true;
    const unsigned recent = s->card_usual;
    for(unsigned k = recent ? 0U : 1U; k < 2U + sizeof(usual); k++) {
        const unsigned i = k ? k - 1U : recent;
        if(k && (i ? i == recent : !s->card_learned)) continue; /* tried, or nothing learned */
        *next =
            live_prefix_trial(s, i ? usual[i - 1U] : s->card_phase, LIVE_CONTRAST_FIRST, &lock);
        if(live_strong(&lock.prefix, LIVE_CONTRAST_FIRST) ||
           (live_certain(&lock.prefix) && !lock.prefix.bad &&
            live_contrast(&lock.prefix) >= LIVE_CONTRAST_PARITY)) {
            s->card_usual = i;
            return lock;
        }
    }
    *current = false;
    CardLock best = {0};
    uint64_t tried = 0;
    for(unsigned k = 0, center = 0; k < 18U; k++) {
        /* Eleven coarse phases, then those around the best one. */
        if(k == 11U) center = best.half_samples + 36;
        const int at = k < 11U ? (int)k * 4 : (int)center + (int)k - 14;
        if(at < 0 || at > 40 || (tried & (1ULL << at))) continue;
        tried |= 1ULL << at;
        /* Once every bit of a full prefix is firm, only contrast can beat it. */
        const bool full = live_strong(&best.prefix, 0U) && best.prefix.symbols == PREFIX_SYMBOLS;
        live_prefix_trial(s, at - 36, full ? live_contrast(&best.prefix) : 0U, &lock);
        if(live_better(&lock.prefix, &best.prefix)) best = lock;
    }
    if(live_strong(&best.prefix, LIVE_CONTRAST_BEST)) {
        s->card_phase = best.half_samples;
        s->card_learned = true;
    }
    return best;
}

static void live_card_trial(SniffPackedStream* s, CardLock lock, uint32_t symbols) {
    frame_init(&s->frame, s->payload);
    const uint32_t step = NATIVE_ETU + (int32_t)NATIVE_ETU * lock.ppm / 1000000;
    card_trial(
        &s->in,
        s->last,
        s->idle,
        (int64_t)s->first * 65536 + lock.half_samples * 32768,
        step,
        symbols,
        0,
        &s->frame);
}

SNIFF_COLD static void live_card_short(SniffPackedStream* s) {
    bool current;
    CardGrid next;
    CardLock lock = live_card_prefix(s, &current, &next);
    if(live_usable(&lock.prefix)) {
        /* A frame shorter than the prefix limit is already completely decoded. */
        if(current && lock.prefix.symbols < 72U)
            s->frame = lock.prefix;
        else {
            s->stats->card_full_trials++;
            live_card_trial(s, lock, SNIFF_LONG_FRAME_BYTES * 9U + 3U);
        }
        if(live_certain(&s->frame)) {
            s->stats->card_fast++;
            return;
        }
    }
    s->stats->card_fallbacks++;
    /* Bounded: 63 candidates. The onset tracker absorbs the remaining half-sample
     * phase and clock steps; a finer grid recovered no more frames in tests. */
    CardLock locks[4] = {0};
    for(int ppm = -300; ppm <= 300; ppm += 300) {
        for(int phase = -36; phase <= 4; phase += 2) {
            CardLock candidate = {.half_samples = phase, .ppm = ppm};
            live_card_trial(s, candidate, 73U);
            s->stats->phase_trials++;
            s->stats->card_trials++;
            if(s->frame.symbols >= 72U) s->frame.partial = false;
            candidate.prefix = s->frame;
            for(unsigned i = 0; i < 4U; i++) {
                if(live_better(&candidate.prefix, &locks[i].prefix)) {
                    for(unsigned j = 3; j > i; j--)
                        locks[j] = locks[j - 1];
                    locks[i] = candidate;
                    break;
                }
            }
        }
    }
    NativeFrame best = {0};
    CardLock winner = {0};
    for(unsigned i = 0; i < 4U && locks[i].prefix.size; i++) {
        s->stats->card_full_trials++;
        live_card_trial(s, locks[i], SNIFF_LONG_FRAME_BYTES * 9U + 3U);
        if(live_better(&s->frame, &best)) {
            best = s->frame;
            winner = locks[i];
        }
    }
    live_card_trial(s, winner, SNIFF_LONG_FRAME_BYTES * 9U + 3U);
}

/* Reader timing trial over an already extracted pause list. Acquisition spans
 * at most ~1600 samples, so all Q16 half-sample arithmetic fits 32 bits. */
static __attribute__((noinline)) NativeFrame live_reader_trial(
    SniffPackedStream* s,
    const uint16_t* centers,
    unsigned count,
    uint32_t step,
    int offset) {
    s->stats->phase_trials++;
    s->stats->reader_trials++;
    NativeFrame f;
    frame_init(&f, s->payload);
    int32_t slot = 0;
    unsigned symbol = 0;
    for(unsigned i = 0; i < count; i++) {
        const int32_t n = ((int32_t)centers[i] - centers[0]) * 65536 - offset * 32768;
        const int32_t q = n < 0 ? -(int32_t)(((uint32_t)-n + step / 2U) / step) :
                                  (int32_t)(((uint32_t)n + step / 2U) / step);
        if(q < 0) {
            f.partial = true;
            break;
        }
        const int32_t index = q / 2;
        const int32_t error = n - q * (int32_t)step;
        const uint32_t residual = (uint32_t)(error < 0 ? -error : error) >> 12;
        f.ambiguous += residual > 96U;
        f.margin += residual < 160U ? 160U - residual : 0U;
        if(index < slot || (index == slot && symbol)) {
            f.partial = true;
            continue;
        }
        while(slot < index) {
            if(slot) put_bit(&f, symbol == 2U);
            slot++;
            symbol = 0;
        }
        symbol = q & 1 ? 2U : 1U;
    }
    if(slot) put_bit(&f, symbol == 2U);
    frame_finish(&f, false);
    if(count < 4U) f.size = 0;
    return f;
}

#define LIVE_PAUSES 512U
_Static_assert(
    SNIFF_LONG_FRAME_BYTES >= 2048U + LIVE_PAUSES * 2U,
    "Pause list borrows unused payload space during acquisition");

SNIFF_COLD static void live_reader_short(
    SniffPackedStream* s,
    bool prefix,
    uint32_t* selected_base,
    int* selected_offset) {
    /* An acquisition region holds only a few decoded bytes. Its pause list
     * borrows the far end of the payload, never overlapping them. */
    uint16_t* centers = (uint16_t*)(void*)(s->payload + 2048U);
    unsigned count = 0;
    s->step = NATIVE_ETU;
    *selected_offset = 0;
    /* Falling edges first: on real captures they are several times steadier than
     * rising ones, for either resting level. The majority level is not a usable
     * polarity: long pulses can make either level the majority. */
    NativeFrame fast = {0};
    NativeFrame kept = {0}; /* first unambiguous reading, whatever its parity */
    uint8_t kept_data[16], kept_parity[2] = {0};
    uint32_t kept_base = 0;
    bool kept_idle = false, kept_placed = false;
    bool reference = false;
    /* A first transition that rises can be the line leaving its low rest level
     * just before the first pulse, or the end of a pulse that was hidden. */
    const bool rises = level(&s->in, s->first);
    for(unsigned pass = 0; pass < 4U; pass++) {
        /* Falling edges; rising edges; rising edges without that first rise.
         * The last pass only restores the better list for the search below. */
        if(pass == 2U && (kept_placed || !rises)) continue;
        s->idle = pass == 3U ? reference : pass != 0U;
        if(pass == 3U && kept.size) {
            /* No reading had clean parity, but an unambiguous one stands:
             * encrypted parity is not a timing error. */
            memcpy(s->payload, kept_data, sizeof(kept_data));
            memcpy(s->payload + SNIFF_LONG_FRAME_BYTES, kept_parity, sizeof(kept_parity));
            s->frame = kept;
            s->idle = kept_idle;
            *selected_base = kept_base;
            s->stats->reader_fast++;
            s->stats->reader_low_starts += rises;
            return;
        }
        PauseScan scan = {&s->in, s->first, s->last, s->idle, false};
        uint32_t center;
        count = 0;
        while(count < LIVE_PAUSES && next_pause(&scan, &center))
            centers[count++] = center;
        const unsigned skip = pass == 2U && count;
        *selected_base = count ? centers[skip] : 0U;
        if(pass == 3U || count <= skip) continue;
        const NativeFrame trial = live_reader_trial(s, centers + skip, count - skip, s->step, 0);
        /* The end of a long request is not here yet to tell the two readings of
         * a first rise apart; the rest level is by far the more common one. */
        const bool placed = prefix ? !(pass == 1U && rises) : reader_framed(&trial);
        const bool clean = reader_clean(&trial, prefix);
        if(clean && (placed || prefix)) {
            s->frame = trial;
            s->stats->reader_fast++;
            s->stats->reader_low_starts += rises;
            return;
        }
        /* Eight or more matching parity bits settle a long request. On a short
         * frame read one bit late they can match by chance, so there parity
         * only decides when no reading ends as a request must. */
        if((placed ? !kept_placed : clean && !kept.size) && trial.size <= sizeof(kept_data) &&
           reader_certain(&trial, prefix)) {
            memcpy(kept_data, s->payload, sizeof(kept_data));
            memcpy(kept_parity, s->payload + SNIFF_LONG_FRAME_BYTES, sizeof(kept_parity));
            kept = trial;
            kept_base = *selected_base;
            kept_idle = s->idle;
            kept_placed = placed;
        }
        if(!skip && better(&trial, &fast)) {
            fast = trial;
            reference = s->idle;
        }
    }
    frame_init(&s->frame, s->payload);
    if(!count) return;
    s->stats->reader_fallbacks++;
    /* Bounded: 85 candidates, not 357. Over one acquisition window 500 ppm is
     * under one sample of drift, so finer clock steps repeat the same grid. */
    NativeFrame best = {0};
    for(int ppm = -1000; ppm <= 1000; ppm += 500) {
        const uint32_t step = NATIVE_ETU + (int32_t)NATIVE_ETU * ppm / 1000000;
        for(int offset = -8; offset <= 8; offset++) {
            NativeFrame trial = live_reader_trial(s, centers, count, step, offset);
            if(prefix && trial.size >= 8U) trial.partial = false;
            if(better(&trial, &best)) {
                best = trial;
                s->step = step;
                *selected_offset = offset;
            }
        }
    }
    s->frame = live_reader_trial(s, centers, count, s->step, *selected_offset);
}

static void live_reader_pause(SniffPackedStream* s, uint32_t center) {
    NativeFrame* f = &s->frame;
    if(s->done) return;
    if(++s->reader_pauses > SNIFF_LONG_FRAME_BYTES * 9U + 2U) {
        f->limited = f->partial = s->done = true;
        return;
    }
    const int64_t n = ((int64_t)center - s->reader_base) * 65536 - s->reader_phase;
    /* Nearest half bit slot; none before the first or after the longest frame. */
    const uint64_t rounded = n + s->step / 2U;
    if(n < 0 ? -n >= s->step - s->step / 2U :
               rounded >= (uint64_t)s->step * (SNIFF_LONG_FRAME_BYTES * 18U + 4U)) {
        f->partial = s->done = true;
        return;
    }
    const uint32_t q = n < 0 ? 0U : divide(rounded, s->step);
    const uint32_t slot = q / 2U;
    const int32_t error = n - (int64_t)q * s->step;
    const uint32_t residual = (error < 0 ? -error : error) >> 12;
    f->ambiguous += residual > 96U;
    f->margin += residual < 160U ? 160U - residual : 0U;
    if(slot < s->reader_slot || (slot == s->reader_slot && s->reader_symbol)) {
        f->partial = true;
        return;
    }
    while(s->reader_slot < slot) {
        if(s->reader_slot && !put_bit(f, s->reader_symbol == 2U)) {
            s->done = true;
            return;
        }
        s->reader_slot++;
        s->reader_symbol = 0;
    }
    s->reader_symbol = q & 1U ? 2U : 1U;
    /* Track slow phase drift without resetting the ISO-DEP frame at a feed
     * boundary. Trailing edges remain the timing reference. */
    if(s->reader_pauses > 2U && error > -(int32_t)(s->step / 4U) &&
       error < (int32_t)(s->step / 4U))
        s->reader_phase += error / 8;
}

/* Steady state of a locked long card reply. */
static __attribute__((noinline)) void live_card_fast(SniffPackedStream* s) {
    if(s->in.samples <= NATIVE_GAP + 2U || s->last <= 21U) return;
    const uint32_t ready = s->in.samples - NATIVE_GAP - 2U, seen = s->last - 21U;
    CardGrid grid = {s->whole, s->fraction};
    s->card_symbol += card_symbols(
        &s->in,
        s->idle,
        s->step,
        &grid,
        ready < seen ? ready : seen,
        UINT32_MAX,
        false,
        0,
        &s->frame);
    s->whole = grid.whole;
    s->fraction = grid.fraction;
    if(s->frame.limited) s->done = true;
}

static void live_card_drain(SniffPackedStream* s, bool final) {
    NativeFrame* f = &s->frame;
    while(!s->done) {
        if(s->card_symbol > 8U) {
            live_card_fast(s);
            if(s->done) return;
        }
        const uint32_t a = s->whole + ((s->fraction + 65535U) >> 16);
        const uint32_t b = s->whole + ((s->fraction + s->step / 2U + 65535U) >> 16);
        const uint32_t c = s->whole + ((s->fraction + s->step + 65535U) >> 16);
        if(c > s->in.samples || (!final && a + NATIVE_GAP >= s->in.samples)) return;
        if(a >= b || b >= c) {
            s->failed = true;
            return;
        }
        /* As in card_trial(): only samples up to the last transition count, and
         * a symbol past it waits for more edges or the end of the region. */
        if(!final && c > s->last) return;
        uint32_t x = a < s->last ? activity(&s->in, a, b < s->last ? b : s->last, s->idle) : 0U;
        const uint32_t y = b < s->last ? activity(&s->in, b, c < s->last ? c : s->last, s->idle) :
                                         0U;
        bool settles = false;
        if(x > 2U && y > 1U) {
            uint32_t w = window(&s->in, a) ^ (s->idle ? UINT32_MAX : 0U);
            if(a + 32U > s->last) w &= ~(UINT32_MAX >> (s->last - a));
            settles =
                card_settles(w >> (32U - (b - a)), w << (b - a) >> (32U - (c - b)), b - a, c - b);
            if(settles) x = 0;
        }
        const bool erasure = x < 2U && y < 2U;
        if(erasure && a + NATIVE_GAP >= s->last) {
            /* A sparse interior interval may acquire another edge later. Only
             * the scanner's confirmed end-of-region can turn it into EOF. */
            if(!final) return;
            s->done = true;
            return;
        }
        const uint32_t nx = normalized_activity(x, b - a), ny = normalized_activity(y, c - b);
        const bool one = nx > ny;
        if(!s->card_symbol && !one) {
            f->partial = s->done = true;
            return;
        }
        if(s->card_symbol) {
            f->ambiguous += erasure || nx == ny;
            f->margin += nx > ny ? nx - ny : ny - nx;
            if(!put_bit(f, one)) {
                s->done = true;
                return;
            }
        }
        int32_t adjust = 0;
        if(s->card_symbol > 1U && !settles) {
            const uint32_t half = s->fraction + (one ? 0 : s->step / 2U);
            uint32_t on = s->whole + ((half + 65535U) >> 16);
            const uint32_t end = one ? b : c;
            while(on < end && level(&s->in, on) == s->idle)
                on++;
            if(on < end) {
                const int32_t error = (int32_t)(on - s->whole) * 65536 - (int32_t)half - 65536;
                if(error > -(int32_t)(s->step / 4U) && error < (int32_t)(s->step / 4U))
                    adjust = error / 8;
            }
        }
        s->card_symbol++;
        const uint32_t next = s->fraction + s->step + adjust;
        s->whole += next >> 16;
        s->fraction = next & 65535U;
        if(a > s->last) {
            s->done = true;
            return;
        }
    }
}

SNIFF_COLD static void live_promote(SniffPackedStream* s) {
    /* The ST25 transparent output can change its resting level between reader
     * and card activity. Use the acquired region's majority rather
     * than the unrelated level before its first transition. */
    s->idle = ones(&s->in, s->first, s->last + 1U) > (s->last - s->first + 1U) / 2U;
    s->card = s->dense >= 6U;
    s->stats->promotions++;
    if(s->card) {
        bool current;
        CardGrid next;
        CardLock lock = live_card_prefix(s, &current, &next);
        if(live_usable(&lock.prefix)) {
            s->stats->card_fast++;
            if(current && lock.prefix.symbols == PREFIX_SYMBOLS) {
                /* The accepted prefix is decoded already: carry on after it. */
                s->whole = next.whole;
                s->fraction = next.fraction;
                s->step = NATIVE_ETU;
                s->card_symbol = 73U;
                s->frame = lock.prefix;
                s->locked = true;
                return;
            }
        } else {
            s->stats->card_fallbacks++;
            /* Search only the bounded prefix. Full-frame retry after an error
             * is impossible once old waveform bytes leave the history. */
            lock = (CardLock){0};
            for(int ppm = -300; ppm <= 300; ppm += 300) {
                for(int phase = -36; phase <= 4; phase += 2) {
                    CardLock candidate = {.half_samples = phase, .ppm = ppm};
                    live_card_trial(s, candidate, 73U);
                    s->stats->phase_trials++;
                    s->stats->card_trials++;
                    if(s->frame.symbols >= 72U) s->frame.partial = false;
                    if(live_better(&s->frame, &lock.prefix)) {
                        candidate.prefix = s->frame;
                        lock = candidate;
                    }
                }
            }
        }
        const int64_t start = (int64_t)s->first * 65536 + lock.half_samples * 32768;
        s->whole = start > 0 ? (uint64_t)start >> 16 : 0;
        s->fraction = start > 0 ? (uint32_t)start & 65535U : 0;
        s->step = NATIVE_ETU + (int32_t)NATIVE_ETU * lock.ppm / 1000000;
        s->card_symbol = 0;
        frame_init(&s->frame, s->payload);
        s->stats->card_full_trials++;
    } else {
        uint32_t base = 0;
        int offset = 0;
        live_reader_short(s, true, &base, &offset);
        s->reader_base = base;
        s->reader_phase = offset * 32768;
        s->reader_slot = s->reader_pauses = s->reader_symbol = 0;
        frame_init(&s->frame, s->payload);
        PauseScan scan = {&s->in, s->first, s->last - 1U, s->idle, false};
        uint32_t center;
        while(next_pause(&scan, &center)) {
            /* A first rise that is not a pulse lies before the base. */
            if(s->reader_pauses || center >= base) live_reader_pause(s, center);
        }
    }
    s->locked = true;
}

SNIFF_COLD static void live_region_finish(SniffPackedStream* s, bool cut) {
    if(!s->active) return;
    s->active = false;
    if(s->edges < 4U || s->last <= s->first) return;
    s->stats->regions++;
    s->card = s->dense >= 6U;
    if(!s->locked) {
        s->idle = ones(&s->in, s->first, s->last + 1U) > (s->last - s->first + 1U) / 2U;
        if(s->card)
            live_card_short(s);
        else {
            uint32_t base;
            int offset;
            live_reader_short(s, false, &base, &offset);
        }
    } else if(s->card) {
        live_card_drain(s, true);
        frame_finish(&s->frame, true);
    } else {
        if(s->reader_slot && !s->frame.limited) put_bit(&s->frame, s->reader_symbol == 2U);
        frame_finish(&s->frame, false);
        if(s->reader_pauses < 4U) s->frame.size = 0;
    }
    NativeFrame* f = &s->frame;
    f->partial |= cut;
    if(!f->size || !f->bits) {
        s->stats->rejected++;
        return;
    }
    const SniffLogView view = {
        .start = s->origin + s->first,
        .end = s->origin + s->last,
        .size = f->size,
        .bits = f->bits,
        .parity_errors = f->bad,
        .direction = s->card ? 'C' : 'R',
        .truncated = f->partial,
        .data = f->data,
        .parity_bad = f->parity};
    if(!sniff_log_append_data(s->log, &view)) {
        s->failed |= !s->log->full;
        return;
    }
    s->stats->ambiguous_bits += f->ambiguous;
    s->stats->parity_bad += f->bad;
    s->stats->partial_frames += f->partial;
    s->stats->frame_limits += f->limited;
    if(s->card) {
        s->stats->card_frames++;
        if(f->size > s->stats->max_card_bytes) s->stats->max_card_bytes = f->size;
    } else
        s->stats->reader_frames++;
}

SNIFF_COLD SniffPackedStream*
    sniff_packed_stream_init(void* memory, size_t size, SniffLog* log, SniffNativeStats* stats) {
    if(!memory || size < sizeof(SniffPackedStream) || !log || !stats) return NULL;
    SniffPackedStream* s = memory;
    memset(s, 0, sizeof(*s));
    memset(log, 0, sizeof(*log));
    memset(stats, 0, sizeof(*stats));
    s->log = log;
    s->stats = stats;
    s->in.data = s->history;
    s->in.mask = LIVE_HISTORY - 1U;
    return s;
}

uint8_t* sniff_packed_stream_input(SniffPackedStream* s) {
    return s->input;
}
uint64_t sniff_packed_stream_position(const SniffPackedStream* s) {
    return s->bytes;
}

/* Scan 32 samples at a time through silence, acquisition and locked card
 * replies. Stops before any word that needs an exact per-sample decision: a
 * region starting or ending, promotion, card/reader classification, or a
 * locked reader frame. The byte loop handles those and then returns here. */
static size_t live_words(SniffPackedStream* s, const uint8_t* data, size_t bytes) {
    size_t used = 0;
    unsigned pending = 0;
    if(s->active && s->locked && !s->card) return 0;
    while(bytes - used >= 4U) {
        const uint32_t at = (uint32_t)s->bytes * 8U;
        /* Card modulation puts a transition in every word. Two such words in a
         * row cannot hold a gap, so a run of them needs no other decision. */
        if(s->active && s->edges >= 4U && s->dense >= 6U && at - s->last_global <= 32U) {
            const uint32_t slot = (uint32_t)s->bytes & (LIVE_HISTORY - 1U);
            uint32_t words = (bytes - used) / 4U, room = (LIVE_HISTORY - slot) / 4U;
            if(words > room) words = room;
            if(s->locked)
                room = 16U - pending;
            else {
                const uint32_t length = at - s->in.offset - s->first;
                room = length < LIVE_ACQUIRE ? (LIVE_ACQUIRE - 1U - length) / 32U : 0U;
            }
            if(words > room) words = room;
            const uint8_t* from = data + used;
            uint8_t* to = s->history + slot;
            uint32_t n = 0, final = 0, before = s->previous;
            while(n < words) {
                uint32_t raw;
                memcpy(&raw, from + n * 4U, sizeof(raw));
                const uint32_t v = __builtin_bswap32(raw);
                const uint32_t edges = v ^ (v >> 1 | before << 31);
                if(!edges) break;
                memcpy(to + n * 4U, &raw, sizeof(raw));
                final = edges;
                before = v; /* only its last sample survives the shift */
                n++;
            }
            if(n) {
                if(!slot) memcpy(s->history + LIVE_HISTORY, s->history, 4U);
                s->previous = before & 1U;
                s->last_global = at + n * 32U - 1U - __builtin_ctz(final);
                s->last = s->last_global - s->in.offset;
                s->in.samples = at + n * 32U - s->in.offset;
                s->bytes += n * 4U;
                used += n * 4U;
                if(s->locked) {
                    pending += n;
                    if(pending == 16U) {
                        live_card_drain(s, false);
                        pending = 0;
                    }
                }
                continue;
            }
        }
        const uint32_t v = be32(data + used);
        const uint32_t edges = v ^ (v >> 1 | (uint32_t)s->previous << 31);
        if(s->active) {
            if(!s->locked && at + 32U - s->in.offset - s->first >= LIVE_ACQUIRE) break;
            if(!edges) {
                if(at + 32U - s->last_global >= NATIVE_GAP) break;
            } else {
                const uint32_t first = __builtin_clz(edges);
                const uint32_t distance = at + first - s->last_global;
                if(distance >= NATIVE_GAP) break;
                if(!s->locked) {
                    if(s->edges < 4U) break;
                    if(s->dense < 6U && (distance <= 2U || (edges & (edges >> 1 | edges >> 2))))
                        break;
                }
                s->last_global = at + 31U - __builtin_ctz(edges);
                s->last = s->last_global - s->in.offset;
                s->previous = v & 1U;
            }
            s->in.samples = at + 32U - s->in.offset;
        } else if(edges)
            break;
        const uint32_t slot = (uint32_t)s->bytes & (LIVE_HISTORY - 1U);
        memcpy(s->history + slot, data + used, 4U);
        if(!slot) memcpy(s->history + LIVE_HISTORY, data + used, 4U);
        s->bytes += 4U;
        used += 4U;
        if(s->locked && s->active && ++pending == 16U) {
            live_card_drain(s, false);
            pending = 0;
        }
    }
    if(pending) live_card_drain(s, false);
    return used;
}

bool sniff_packed_stream_feed(SniffPackedStream* s, const uint8_t* data, size_t bytes) {
    if(!s || (bytes && !data) || s->failed || s->log->full) return false;
    s->stats->feed_calls++;
    for(size_t i = 0; i < bytes; i++) {
        if(!(s->bytes & 3U) && s->seeded && !s->dropping) {
            i += live_words(s, data + i, bytes - i);
            if(s->failed) return false;
            if(i == bytes) break;
        }
        const uint8_t value = data[i];
        const uint32_t slot = (uint32_t)s->bytes & (LIVE_HISTORY - 1U);
        s->history[slot] = value;
        if(slot < 4U) s->history[LIVE_HISTORY + slot] = value;
        const uint32_t base = (uint32_t)s->bytes * 8U;
        if(!s->seeded) {
            s->previous = (value & 0x80U) != 0;
            s->last_global = base;
            s->seeded = true;
        }
        unsigned dropped = s->dropping ? 8U : 0U;
        uint32_t changes = value ^ ((value >> 1) | (s->previous ? 0x80U : 0U));
        while(changes) {
            const unsigned bit = __builtin_clz(changes) - 24U;
            changes &= ~(0x80U >> bit);
            const uint32_t at = base + bit;
            const bool current = (value & (0x80U >> bit)) != 0;
            const uint32_t distance = at - s->last_global;
            if(s->dropping && distance >= NATIVE_GAP) {
                dropped = bit;
                s->dropping = false;
                s->stats->recovery_resumes++;
                s->stats->recovery_waiting = 0;
            }
            if(!s->dropping) {
                if(s->active && distance >= NATIVE_GAP) live_region_finish(s, false);
                if(!s->active && !s->log->full) {
                    const uint64_t absolute = s->bytes * 8U + bit;
                    s->origin = absolute >= 32U ? (absolute & ~7ULL) - 32U : 0;
                    s->in.offset = (uint32_t)s->origin;
                    s->first = at - s->in.offset;
                    s->last = s->first;
                    s->edges = s->dense = 0;
                    s->locked = s->done = false;
                    s->idle = s->previous;
                    s->active = true;
                }
                if(s->active) {
                    const uint32_t local = at - s->in.offset;
                    if(s->edges) {
                        if(!s->locked) s->dense += distance <= 2U;
                        if(s->locked && !s->card && s->previous != s->idle && distance >= 3U &&
                           distance <= 2U * NATIVE_ETU / 65536U)
                            live_reader_pause(s, local * 2U - 5U);
                    }
                    s->edges++;
                    s->last = local;
                }
            }
            s->last_global = at;
            s->previous = current;
        }
        s->bytes++;
        s->in.samples = base + 8U - s->in.offset;
        const uint32_t quiet = base + 8U - s->last_global;
        s->stats->recovery_skipped_samples += dropped;
        if(s->dropping) {
            if(quiet >= NATIVE_GAP) {
                s->dropping = false;
                s->stats->recovery_resumes++;
                s->stats->recovery_waiting = 0;
            }
        } else if(s->active) {
            if(quiet >= NATIVE_GAP)
                live_region_finish(s, false);
            else {
                if(!s->locked && s->in.samples - s->first >= LIVE_ACQUIRE) live_promote(s);
                if(s->locked && s->card) live_card_drain(s, false);
            }
        }
        if(s->failed || s->log->full) return false;
    }
    s->stats->samples = live_sat(s->bytes * 8U);
    return true;
}

SNIFF_COLD void sniff_packed_stream_gap(SniffPackedStream* s, uint64_t next_byte) {
    if(!s) return;
    /* Keep only a trusted decoded prefix, explicitly partial. Never append
     * the post-loss suffix to it. No expensive short-frame search on loss. */
    if(s->active && s->locked) live_region_finish(s, true);
    s->active = false;
    s->seeded = false;
    s->dropping = true;
    s->bytes = next_byte;
    s->stats->recovery_waits++;
    s->stats->recovery_waiting = 1;
    s->log->gaps++;
    s->log->limited = true;
    const SniffLogView gap = {.direction = '!', .start = next_byte * 8U, .end = next_byte * 8U};
    if(!sniff_log_append_data(s->log, &gap)) s->failed |= !s->log->full;
}

bool sniff_packed_stream_finish(SniffPackedStream* s) {
    if(!s) return false;
    if(s->active) live_region_finish(s, s->in.samples - s->last < NATIVE_GAP);
    s->stats->samples = live_sat(s->bytes * 8U);
    return !s->failed;
}

SNIFF_COLD bool sniff_packed_stream_validate(SniffPackedStream* s) {
    if(!s || s->failed || !sniff_log_validate(s->log)) return false;
    s->stats->crc_ok = s->stats->crc_bad = 0;
    for(size_t i = 0; i < s->log->count; i++) {
        SniffLogView v;
        if(!sniff_log_get(s->log, i, &v)) return false;
        s->stats->crc_ok += v.crc == SniffIntegrityMatch;
        s->stats->crc_bad += v.crc == SniffIntegrityDiff;
    }
    return true;
}
