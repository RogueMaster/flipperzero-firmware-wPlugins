/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "sniff_packed_decode.h"
#include <string.h>

/* This plugin is much smaller than the 14443A one: speed costs no capture buffer. */
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("O2")
#endif

/* FeliCa (JIS X 6319-4) live decoder, behind the same functions as the 14443A one.
 *
 * Reader and card talk alike: every bit is one half high and one half low, and the first
 * half gives its value. A message is at least 48 bits of 0, the sync bytes B2 4D, a
 * length, the data and a CRC. The data starts with the length and ends with the CRC;
 * the preamble and the sync bytes are not stored.
 * Only the content tells who talks: commands have an even code, answers an odd one.
 * SEAC cards, and any card after a PING (F0), answer with the code of the command, so
 * those answers are shown as the reader. */

/* Bit lengths in a row that make a preamble. Even, so that it starts and ends with
 * opposite changes: a high that lasts longer than a low then cancels out. */
#define EDGES_ALIKE 16U
#define SYNC        0x9A5965A6U /* B2 4D in halves */
#define HALVES_LOST 6U /* without a change: the message has stopped. 2 are normal */

typedef enum {
    StateIdle,
    StateSync, /* in a preamble */
    StateData,
} State;

struct SniffPackedStream {
    SniffLog* log;
    SniffNativeStats* stats;
    uint64_t bytes;
    uint32_t word; /* the newest samples, up to 32 */
    uint8_t word_bytes;
    /* Sample numbers are 32 bits and wrap: compare differences only. */
    uint32_t last; /* newest change */
    uint32_t run; /* time between the two changes before it */
    uint32_t start; /* first change of this preamble or message */
    uint32_t origin; /* sample that 'next' counts from */
    int32_t next; /* middle of the coming half, in 1/256 sample */
    int32_t half; /* length of a half, in 1/256 sample */
    uint32_t halves; /* the newest 32 */
    uint16_t bits;
    uint16_t sure; /* bits at the last change */
    uint16_t ambiguous;
    uint8_t alike;
    uint8_t steady; /* halves since the last change */
    uint8_t state;
    bool inverted;
    bool second; /* the next half is the second one of its bit */
    bool first; /* level of the first one */
    bool failed;
    bool previous;
    bool seeded; /* previous is known */
    uint8_t input[SNIFF_PACKED_FEED_BYTES];
    uint8_t data[257]; /* length byte 255, and the CRC */
};
_Static_assert(
    sizeof(struct SniffPackedStream) <= SNIFF_PACKED_STREAM_WORK_BYTES,
    "FeliCa decoder does not fit in the workspace");

static void idle(SniffPackedStream* s) {
    s->state = StateIdle;
    s->alike = 0;
}

static void message_end(SniffPackedStream* s, bool complete) {
    const bool data = s->state == StateData;
    idle(s);
    if(!data) return;
    if(!complete) s->bits = s->sure;
    if(s->bits < 8U) {
        s->stats->rejected++;
        return;
    }
    const uint64_t now = s->bytes * 8U; /* the end may lie a little ahead */
    const uint32_t end = complete ? s->origin + (uint32_t)((s->next - s->half / 2) / 256) :
                                    s->last;
    const bool card = s->bits >= 16U && (s->data[1] & 1U);
    SniffLogView view = {
        .start = now - (int32_t)((uint32_t)now - s->start),
        .end = now - (int32_t)((uint32_t)now - end),
        .size = (s->bits + 7U) / 8U,
        .bits = s->bits,
        .direction = card ? 'C' : 'R',
        .truncated = !complete,
        .data = s->data};
    /* The log counts the bits of an unfinished byte from the lowest one. */
    if(s->bits % 8U) s->data[s->bits / 8U] >>= 8U - s->bits % 8U;
    if(!sniff_log_append_data(s->log, &view)) {
        s->failed |= !s->log->full;
        return;
    }
    s->stats->ambiguous_bits += s->ambiguous;
    s->stats->partial_frames += view.truncated;
    if(card) {
        s->stats->card_frames++;
        if(view.size > s->stats->max_card_bytes) s->stats->max_card_bytes = view.size;
    } else
        s->stats->reader_frames++;
}

static void half_bit(SniffPackedStream* s, bool level) {
    s->steady++;
    if(s->state == StateSync) {
        s->halves = s->halves << 1 | level;
        s->inverted = s->halves == ~SYNC;
        if(s->inverted || s->halves == SYNC) {
            s->state = StateData;
            s->bits = s->sure = s->ambiguous = 0;
            s->second = false;
            s->stats->regions++;
        } else if(s->steady > 2U)
            idle(s);
        return;
    }
    s->second = !s->second;
    if(s->second) {
        s->first = level;
    } else {
        const uint32_t at = s->bits / 8U, bit = s->bits % 8U;
        if(!bit) s->data[at] = 0;
        s->data[at] |= (s->first != s->inverted) << (7U - bit);
        if(s->first == level) s->ambiguous++; /* no change inside this bit */
        s->bits++;
        if(bit == 7U && s->bits == (s->data[0] + 2U) * 8U) {
            message_end(s, true);
            return;
        }
    }
    if(s->steady >= HALVES_LOST) message_end(s, false);
}

/* The level did not change up to this sample: take the halves whose middle has passed. */
static void steady_until(SniffPackedStream* s, uint32_t at, bool level) {
    while(s->state != StateIdle && (int32_t)(at - s->origin) * 256 > s->next) {
        s->next += s->half;
        half_bit(s, level);
    }
}

static void change(SniffPackedStream* s, uint32_t at, bool level_before) {
    steady_until(s, at, level_before);
    const uint32_t run = at - s->last, bit = run + s->run;
    s->run = run;
    s->last = at;
    if(s->state != StateIdle) {
        /* Halves begin at a change: follow the sender's clock, but slowly. At 424 kbit/s a
         * half is 2.4 samples long, so a single change may be almost half of it off. */
        const int32_t error = (int32_t)(at - s->origin) * 256 - (s->next - s->half / 2);
        s->next += error / (s->state == StateSync ? 8 : 16);
        s->origin += s->next / 256;
        s->next %= 256;
        s->steady = 0;
        s->sure = s->bits;
        return;
    }
    /* A preamble changes every half. The sum of a high and a low is exact even if the
     * receiver makes one of them longer: 9.44 samples at 212 kbit/s, 4.72 at 424. */
    const int32_t half = bit - 8U <= 3U ? 1208 : bit - 4U <= 2U ? 604 : 0;
    if(!half || half != s->half || !s->alike) {
        s->alike = half != 0;
        s->half = half;
        s->start = at - bit;
        return;
    }
    if(++s->alike < EDGES_ALIKE) return;
    const int32_t error = (int32_t)(at - s->start) * 256 - (int32_t)(EDGES_ALIKE + 1U) * half;
    if(error > 3 * 256 || error < -3 * 256) {
        s->alike = 0;
        return;
    }
    s->state = StateSync;
    s->halves = 0;
    s->steady = 0;
    s->origin = at;
    s->next = half / 2 - error / 2; /* between what both ends of the stretch say */
}

static void feed_word(SniffPackedStream* s) {
    const uint32_t word = s->word, base = (uint32_t)s->bytes * 8U - 32U;
    uint32_t changes = word ^ (word >> 1 | (uint32_t)s->previous << 31);
    while(changes) {
        const uint32_t bit = __builtin_clz(changes);
        changes &= ~(0x80000000U >> bit);
        change(s, base + bit, !(word & (0x80000000U >> bit)));
    }
    s->previous = word & 1U;
    steady_until(s, base + 32U, s->previous);
}

SniffPackedStream*
    sniff_packed_stream_init(void* memory, size_t size, SniffLog* log, SniffNativeStats* stats) {
    if(!memory || size < sizeof(SniffPackedStream) || !log || !stats) return NULL;
    SniffPackedStream* s = memory;
    memset(s, 0, sizeof(*s));
    memset(log, 0, sizeof(*log));
    memset(stats, 0, sizeof(*stats));
    s->log = log;
    s->stats = stats;
    return s;
}

uint8_t* sniff_packed_stream_input(SniffPackedStream* s) {
    return s->input;
}
uint64_t sniff_packed_stream_position(const SniffPackedStream* s) {
    return s->bytes;
}

bool sniff_packed_stream_feed(SniffPackedStream* s, const uint8_t* data, size_t bytes) {
    if(!s || (bytes && !data) || s->failed || s->log->full) return false;
    s->stats->feed_calls++;
    while(bytes--) {
        if(!s->seeded) {
            s->previous = *data >> 7;
            s->seeded = true;
        }
        s->word = s->word << 8 | *data++;
        s->bytes++;
        if(++s->word_bytes < 4U) continue;
        s->word_bytes = 0;
        feed_word(s);
        if(s->failed || s->log->full) return false;
    }
    const uint64_t samples = s->bytes * 8U;
    s->stats->samples = samples > UINT32_MAX ? UINT32_MAX : samples;
    return true;
}

void sniff_packed_stream_gap(SniffPackedStream* s, uint64_t next_byte) {
    if(!s) return;
    message_end(s, false);
    /* Every message starts with a preamble, so just look for the next one. */
    s->bytes = next_byte;
    s->last = (uint32_t)next_byte * 8U;
    s->word_bytes = 0;
    s->seeded = false;
    s->stats->recovery_waits++;
    s->log->gaps++;
    s->log->limited = true;
    const SniffLogView gap = {.direction = '!', .start = next_byte * 8U, .end = next_byte * 8U};
    if(!sniff_log_append_data(s->log, &gap)) s->failed |= !s->log->full;
}

bool sniff_packed_stream_finish(SniffPackedStream* s) {
    if(!s) return false;
    message_end(s, false);
    return !s->failed;
}

bool sniff_packed_stream_validate(SniffPackedStream* s) {
    return s && !s->failed && sniff_log_validate(s->log);
}
