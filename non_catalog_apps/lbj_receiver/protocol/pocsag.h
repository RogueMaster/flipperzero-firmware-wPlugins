/**
 * POCSAG 1200 receiver core: demodulated pulses in, error-corrected codewords out.
 *
 * Plain C with no Flipper dependencies, so the same code runs in the host tests.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define POCSAG_SYNC_WORD       0x7CD215D8UL
#define POCSAG_IDLE_WORD       0x7A89C197UL
#define POCSAG_BATCH_CODEWORDS 16
#define POCSAG_BAUD            1200

/** PocsagEvent.errors value of a codeword that could not be corrected */
#define POCSAG_CW_BAD 0xFF

typedef enum {
    PocsagEventSync, /**< sync word seen, a batch starts */
    PocsagEventCodeword, /**< next codeword of the batch */
    PocsagEventLost, /**< end of the transmission (or sync lost) */
} PocsagEventType;

typedef struct {
    PocsagEventType type;
    bool first; /**< Sync: found while hunting (new transmission), not at a batch boundary */
    uint8_t index; /**< Codeword: position in the batch, 0..15 */
    uint8_t errors; /**< Codeword: corrected bits 0..2, or POCSAG_CW_BAD */
    uint32_t codeword; /**< Codeword: value after correction (as received when bad) */
} PocsagEvent;

typedef void (*PocsagCallback)(const PocsagEvent* event, void* context);

typedef struct {
    PocsagCallback callback;
    void* context;

    /* bit clock, in units of 1/3 us so that one bit is exactly 2500 */
    uint32_t phase;
    uint32_t high_time;
    uint32_t prev_duration;
    bool prev_level;
    bool have_prev;

    /* framing */
    uint32_t shift;
    bool synced;
    bool inverted;
    uint8_t bit_count;
    uint8_t cw_index;
    uint8_t bad_run;

    /* counters for the status screen */
    uint32_t stat_sync;
    uint32_t stat_cw_ok;
    uint32_t stat_cw_bad;
} PocsagDecoder;

void pocsag_decoder_init(PocsagDecoder* decoder, PocsagCallback callback, void* context);

/** Drop the current transmission (reports Lost when one was in progress). */
void pocsag_decoder_reset(PocsagDecoder* decoder);

/**
 * Feed one pulse from the demodulator.
 * @param level     level of the data line during the pulse
 * @param duration  pulse length in microseconds
 */
void pocsag_decoder_feed(PocsagDecoder* decoder, bool level, uint32_t duration);

/** Feed one already-sliced bit (used by the pulse path and by tests). */
void pocsag_decoder_feed_bit(PocsagDecoder* decoder, bool bit);

/**
 * Correct up to two bit errors of a codeword in place.
 * @return number of corrected bits, or POCSAG_CW_BAD
 */
uint8_t pocsag_codeword_correct(uint32_t* codeword);

/** Build a codeword from its 21 payload bits (flag bit + 20 bits). */
uint32_t pocsag_codeword_encode(uint32_t data21);

static inline bool pocsag_codeword_is_message(uint32_t codeword) {
    return (codeword & 0x80000000UL) != 0;
}

#ifdef __cplusplus
}
#endif
