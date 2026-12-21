#include "pocsag.h"

#include <stddef.h>

/* One bit at 1200 Bd is 833.33 us. Time is kept in thirds of a microsecond so
 * the bit length is an integer and the clock does not drift over a batch. */
#define BIT_TIME      2500U
#define HALF_BIT_TIME (BIT_TIME / 2)
/* Pulses shorter than this are noise as far as clock recovery is concerned */
#define EDGE_MIN_TIME (BIT_TIME * 2 / 5)
/* No real data holds the line this long: a codeword is 32 bits */
#define MAX_PULSE_US  (48U * 1000000U / POCSAG_BAUD)

#define SYNC_ERRORS_ON_GRID  2
#define SYNC_ERRORS_OFF_GRID 1
/* Give up on a batch after this many unreadable codewords in a row */
#define BAD_RUN_LIMIT        8

#define BCH_GENERATOR 0x769U

/* Error positions for every correctable syndrome of the (31,21) code:
 * high byte = first bit position + 1, low byte = second bit position + 1 (0 = none) */
static uint16_t bch_lut[1024];
static bool bch_lut_ready = false;

static inline uint8_t bit_count32(uint32_t v) {
    v = v - ((v >> 1) & 0x55555555UL);
    v = (v & 0x33333333UL) + ((v >> 2) & 0x33333333UL);
    v = (v + (v >> 4)) & 0x0F0F0F0FUL;
    return (uint8_t)((v * 0x01010101UL) >> 24);
}

/* Remainder of a 31-bit word (first transmitted bit in bit 30) */
static uint16_t bch_syndrome(uint32_t word31) {
    for(int8_t i = 30; i >= 10; i--) {
        if(word31 & (1UL << i)) word31 ^= (uint32_t)BCH_GENERATOR << (i - 10);
    }
    return (uint16_t)(word31 & 0x3FF);
}

static void bch_lut_build(void) {
    uint16_t single[31];
    for(size_t i = 0; i < 1024; i++)
        bch_lut[i] = 0;
    for(uint8_t i = 0; i < 31; i++) {
        single[i] = bch_syndrome(1UL << i);
        bch_lut[single[i]] = (uint16_t)((i + 1) << 8);
        for(uint8_t j = 0; j < i; j++) {
            bch_lut[single[i] ^ single[j]] = (uint16_t)(((i + 1) << 8) | (j + 1));
        }
    }
    bch_lut_ready = true;
}

uint8_t pocsag_codeword_correct(uint32_t* codeword) {
    if(!bch_lut_ready) bch_lut_build();

    uint32_t word31 = *codeword >> 1;
    uint8_t errors = 0;

    uint16_t syndrome = bch_syndrome(word31);
    if(syndrome) {
        uint16_t fix = bch_lut[syndrome];
        if(!fix) return POCSAG_CW_BAD;
        word31 ^= 1UL << ((fix >> 8) - 1);
        errors = 1;
        if(fix & 0xFF) {
            word31 ^= 1UL << ((fix & 0xFF) - 1);
            errors = 2;
        }
    }

    uint32_t parity = bit_count32(word31) & 1;
    if(parity != (*codeword & 1)) {
        /* With two bits already flipped this is a third error: detected, not correctable */
        if(++errors > 2) return POCSAG_CW_BAD;
    }

    *codeword = (word31 << 1) | parity;
    return errors;
}

uint32_t pocsag_codeword_encode(uint32_t data21) {
    uint32_t word31 = (data21 & 0x1FFFFFUL) << 10;
    word31 |= bch_syndrome(word31);
    return (word31 << 1) | (bit_count32(word31) & 1);
}

static void pocsag_emit(PocsagDecoder* decoder, const PocsagEvent* event) {
    if(decoder->callback) decoder->callback(event, decoder->context);
}

static void pocsag_batch_start(PocsagDecoder* decoder, bool first) {
    decoder->synced = true;
    decoder->bit_count = 0;
    decoder->cw_index = 0;
    decoder->bad_run = 0;
    decoder->stat_sync++;

    PocsagEvent event = {.type = PocsagEventSync, .first = first};
    pocsag_emit(decoder, &event);
}

static void pocsag_lose(PocsagDecoder* decoder) {
    if(!decoder->synced) return;
    decoder->synced = false;
    decoder->bit_count = 0;

    PocsagEvent event = {.type = PocsagEventLost};
    pocsag_emit(decoder, &event);
}

/* 0: no sync word, 1: sync word, 2: sync word with the bits inverted */
static uint8_t pocsag_match_sync(uint32_t word, uint8_t max_errors) {
    uint8_t distance = bit_count32(word ^ POCSAG_SYNC_WORD);
    if(distance <= max_errors) return 1;
    if(distance >= 32 - max_errors) return 2;
    return 0;
}

void pocsag_decoder_init(PocsagDecoder* decoder, PocsagCallback callback, void* context) {
    if(!bch_lut_ready) bch_lut_build();

    *decoder = (PocsagDecoder){0};
    decoder->callback = callback;
    decoder->context = context;
}

void pocsag_decoder_reset(PocsagDecoder* decoder) {
    pocsag_lose(decoder);
    decoder->phase = 0;
    decoder->high_time = 0;
    decoder->have_prev = false;
    decoder->shift = 0;
}

void pocsag_decoder_feed_bit(PocsagDecoder* decoder, bool bit) {
    decoder->shift = (decoder->shift << 1) | (bit ? 1 : 0);

    if(!decoder->synced) {
        /* The polarity of the data line depends on the radio, so take either */
        uint8_t match = pocsag_match_sync(decoder->shift, SYNC_ERRORS_ON_GRID);
        if(match) {
            decoder->inverted = (match == 2);
            pocsag_batch_start(decoder, true);
        }
        return;
    }

    if(++decoder->bit_count < 32) {
        /* A sync word that is not on the codeword grid means another transmission
         * has started while we were still following the tail of the last one */
        uint8_t match = pocsag_match_sync(decoder->shift, SYNC_ERRORS_OFF_GRID);
        if(match) {
            pocsag_lose(decoder);
            decoder->inverted = (match == 2);
            pocsag_batch_start(decoder, true);
        }
        return;
    }
    decoder->bit_count = 0;

    uint32_t word = decoder->inverted ? ~decoder->shift : decoder->shift;
    bool is_sync = bit_count32(word ^ POCSAG_SYNC_WORD) <= SYNC_ERRORS_ON_GRID;

    if(decoder->cw_index >= POCSAG_BATCH_CODEWORDS) {
        if(is_sync) {
            pocsag_batch_start(decoder, false);
        } else {
            pocsag_lose(decoder);
        }
        return;
    }

    if(is_sync) {
        /* Sync word in the middle of a batch: a new transmission on the same grid */
        pocsag_lose(decoder);
        pocsag_batch_start(decoder, true);
        return;
    }

    PocsagEvent event = {
        .type = PocsagEventCodeword,
        .index = decoder->cw_index++,
        .codeword = word,
    };
    event.errors = pocsag_codeword_correct(&event.codeword);
    if(event.errors == POCSAG_CW_BAD) {
        decoder->stat_cw_bad++;
        decoder->bad_run++;
    } else {
        decoder->stat_cw_ok++;
        decoder->bad_run = 0;
    }
    pocsag_emit(decoder, &event);

    if(decoder->bad_run >= BAD_RUN_LIMIT) pocsag_lose(decoder);
}

/* Integrate and dump: a bit is whatever level the line held for most of the
 * bit period, which rides over short glitches */
static void pocsag_integrate(PocsagDecoder* decoder, bool level, uint32_t time) {
    while(time) {
        uint32_t step = BIT_TIME - decoder->phase;
        if(step > time) step = time;
        if(level) decoder->high_time += step;
        decoder->phase += step;
        time -= step;

        if(decoder->phase >= BIT_TIME) {
            bool bit = decoder->high_time >= HALF_BIT_TIME;
            decoder->phase = 0;
            decoder->high_time = 0;
            pocsag_decoder_feed_bit(decoder, bit);
        }
    }
}

void pocsag_decoder_feed(PocsagDecoder* decoder, bool level, uint32_t duration) {
    if(duration > MAX_PULSE_US) {
        /* Dead air or an unmodulated carrier. The pulse may have begun with the
         * last bits of a codeword, so finish that one before letting go. */
        if(decoder->synced && decoder->bit_count) {
            pocsag_integrate(
                decoder, level, (32U - decoder->bit_count) * BIT_TIME - decoder->phase);
        }
        pocsag_decoder_reset(decoder);
        return;
    }

    uint32_t time = duration * 3;

    /* Clock recovery: an edge between two solid pulses marks a bit boundary.
     * Pull the bit clock a quarter of the way towards it. */
    if(decoder->have_prev && level != decoder->prev_level &&
       decoder->prev_duration >= EDGE_MIN_TIME && time >= EDGE_MIN_TIME) {
        if(decoder->phase < HALF_BIT_TIME) {
            decoder->phase -= decoder->phase / 4;
        } else {
            decoder->phase += (BIT_TIME - decoder->phase) / 4;
        }
    }
    decoder->have_prev = true;
    decoder->prev_level = level;
    decoder->prev_duration = time;

    pocsag_integrate(decoder, level, time);
}
