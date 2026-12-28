/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "sniff_packed_decode.h"
#include <string.h>

/* This plugin is much smaller than the 14443A one: speed costs no capture buffer. */
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("O2")
#endif

/* ISO 15693 live decoder, behind the same functions as the 14443A one.
 *
 * The level of the receiver output means nothing here: it rests high after a reader
 * pause and low after a tag reply. Only its changes count.
 * Reader: every pause ends in one rising edge, and the distance between those edges
 * gives the data. Time is counted in slots of 9.44 us, one pause long.
 * Tag: a bit is two halves, one with 8 periods of the 424 kHz subcarrier and one quiet.
 * The half with more level changes decides. Slow replies are 4 times longer.
 * iCLASS (PicoPass) cards talk the same way, but have commands of 1 or 2 bytes.
 * Not decoded: replies with two subcarriers, and a lone end of frame from the reader. */

/* Durations in 1/256 of a 2 MHz sample. One slot is 128 periods of 13.56 MHz. */
#define SLOT          4833
#define HALF          9666 /* of a fast tag bit */
#define SAMPLES(time) ((time) / 256)

#define READER_TOLERANCE (6 * 256)
#define PAUSE_LONGEST    48U /* nominal 19, about 25 at the receiver output */
#define PAUSE_TOLERANCE  8U /* all pauses of a command are equally long */
#define BURST_GAP        22U /* longer without a change: the subcarrier has stopped */
#define BURST_FOREIGN    12U /* changes in a row that no reader command contains */

typedef enum {
    StateIdle,
    StateReader,
    StateTag,
} State;

struct SniffPackedStream {
    SniffLog* log;
    SniffNativeStats* stats;
    uint64_t bytes;
    uint32_t word; /* the newest samples, up to 32 */
    uint8_t word_bytes;
    /* Sample numbers are 32 bits and wrap: compare differences only. */
    uint32_t last; /* newest change */
    uint32_t fall; /* newest falling edge */
    uint32_t rise; /* newest rising edge */
    uint32_t burst; /* first change of this burst */
    uint32_t burst_gap; /* silence before it */
    uint32_t burst_edges;
    uint32_t pause; /* reader: length of its pauses */
    uint32_t start; /* of this message */
    uint32_t end; /* last change that belongs to it */
    uint32_t origin; /* sample that 'next' counts from */
    int32_t next; /* reader: slot 0 of the next symbol. Tag: end of the running half */
    int32_t half; /* tag: length of a half bit */
    uint16_t slots; /* reader: 8 in a symbol of 1 out of 4, 512 in 1 out of 256 */
    uint16_t bits;
    uint16_t ambiguous;
    uint8_t count[2]; /* tag: changes in each half of this bit */
    uint8_t second; /* tag: in the second half */
    uint8_t state;
    bool started; /* tag: the 1 that ends the start of frame was there */
    bool limited;
    bool failed;
    bool previous;
    bool seeded; /* previous is known */
    uint8_t input[SNIFF_PACKED_FEED_BYTES];
    uint8_t data[SNIFF_LONG_FRAME_BYTES];
};
_Static_assert(
    sizeof(struct SniffPackedStream) <= SNIFF_PACKED_STREAM_WORK_BYTES,
    "ISO 15693 decoder does not fit in the workspace");

static uint32_t ones(uint32_t v) {
    v -= (v >> 1) & 0x55555555U;
    v = (v & 0x33333333U) + ((v >> 2) & 0x33333333U);
    return (((v + (v >> 4)) & 0x0F0F0F0FU) * 0x01010101U) >> 24;
}

/* The next 'count' bits of the message, lowest first. */
static void put_bits(SniffPackedStream* s, uint32_t value, uint32_t count) {
    for(; count; count--, value >>= 1) {
        const uint32_t at = s->bits / 8U, bit = s->bits % 8U;
        if(at == SNIFF_LONG_FRAME_BYTES) {
            s->limited = true;
            return;
        }
        if(!bit) s->data[at] = 0;
        s->data[at] |= (value & 1U) << bit;
        s->bits++;
    }
}

static void message_start(SniffPackedStream* s, State state, uint32_t start) {
    s->state = state;
    s->start = start;
    s->bits = 0;
    s->ambiguous = 0;
    s->limited = false;
    s->stats->regions++;
}

static void message_end(SniffPackedStream* s, bool complete) {
    const bool tag = s->state == StateTag;
    s->state = StateIdle;
    /* Nothing worth showing, or noise: a real command has next to no other edges. */
    if(s->bits < 8U || (!tag && s->ambiguous * 16U > s->bits)) {
        s->stats->rejected++;
        return;
    }
    if(tag && !complete) s->end = s->last;
    const uint64_t now = s->bytes * 8U; /* the end may lie a little ahead */
    SniffLogView view = {
        .start = now - (int32_t)((uint32_t)now - s->start),
        .end = now - (int32_t)((uint32_t)now - s->end),
        .size = (s->bits + 7U) / 8U,
        .bits = s->bits,
        .direction = tag ? 'C' : 'R',
        .truncated = !complete || s->limited || s->bits % 8U,
        .data = s->data};
    if(!sniff_log_append_data(s->log, &view)) {
        s->failed |= !s->log->full;
        return;
    }
    s->stats->ambiguous_bits += s->ambiguous;
    s->stats->partial_frames += view.truncated;
    s->stats->frame_limits += s->limited;
    if(tag) {
        s->stats->card_frames++;
        if(view.size > s->stats->max_card_bytes) s->stats->max_card_bytes = view.size;
    } else
        s->stats->reader_frames++;
}

/* Two pauses 5 slots apart start a command in 1 out of 4, 7 slots in 1 out of 256. */
static void reader_start(SniffPackedStream* s, uint32_t at, uint32_t before, uint32_t start) {
    const uint32_t distance = at - before, pause = at - s->fall;
    if(pause > PAUSE_LONGEST) return;
    if(before - start > 48U) start = before; /* the line already rested low */
    for(uint32_t slots = 5; slots <= 7U; slots += 2U) {
        if(distance - (slots * SLOT / 256U - 3U) > 7U) continue;
        message_start(s, StateReader, start);
        s->end = at;
        s->slots = slots == 5U ? 8U : 512U;
        s->pause = pause;
        s->origin = before;
        s->next = 8 * SLOT;
    }
}

/* A pause in slot 1, 3, 5... stands for the value 0, 1, 2... One in slot 2 is the end. */
static void reader_pause(SniffPackedStream* s, uint32_t at) {
    const bool slow = s->slots != 8U;
    const int32_t time = (int32_t)(at - s->origin) * 256 - s->next;
    int32_t slot = time < 0 ? 0 : (time + SLOT / 2) / SLOT, tolerance = READER_TOLERANCE;
    if(slow) {
        /* Up to 10 ms since the last pause: a clock 0.05% off is already 10 samples off.
         * But after slot 3 only the odd ones are in use. */
        tolerance = SLOT / 2;
        if(slot > 3) {
            slot = time / SLOT | 1;
            tolerance = SLOT;
        }
    }
    const int32_t error = time - slot * SLOT;
    const uint32_t longer = at - s->fall - s->pause + PAUSE_TOLERANCE;
    if(error > tolerance || error < -tolerance || longer > 2U * PAUSE_TOLERANCE) {
        s->ambiguous++; /* not a pause of this command */
        return;
    }
    s->end = at;
    if(slot == 2) {
        message_end(s, !(s->bits % 8U));
        return;
    }
    if(!(slot & 1) || slot >= s->slots) {
        message_end(s, false);
        return;
    }
    put_bits(s, slot / 2, slow ? 8U : 2U);
    /* Follow the reader's clock, and keep the numbers small in a long command. */
    s->next += (slow ? error : error / 4) + s->slots * SLOT;
    s->origin += SAMPLES(s->next);
    s->next %= 256;
}

/* 24 periods between a silence and a quiet half start a reply, 96 in a slow one. Without
 * that half they may be the end of a reply that was missed. Called when it is over. */
static void tag_start(SniffPackedStream* s, uint32_t quiet) {
    const uint32_t length = s->last - s->burst;
    for(uint32_t scale = 1; scale <= 4U; scale += 3U) {
        /* After the burst of a real card the output changes once more, about 15 samples
         * late: 126 samples and then 28 of silence instead of 109 and 39. */
        if(length - (113U * scale - 13U) > 38U || s->burst_edges < 30U * scale ||
           s->burst_gap < 30U || length + quiet - (151U * scale - 14U) > 28U)
            continue;
        message_start(s, StateTag, s->burst);
        s->half = HALF * scale;
        s->started = false;
        s->second = 0;
        s->count[0] = s->count[1] = 0;
        s->origin = s->burst;
        /* The burst that begins now is the busy half of the 1 that ends the start of
         * frame. */
        s->next = (int32_t)(length + quiet) * 256;
    }
}

/* One half bit is over. */
static void tag_half(SniffPackedStream* s) {
    const uint32_t ended = s->origin + SAMPLES(s->next);
    s->next += s->half;
    if(s->next > (1 << 24)) {
        s->origin += SAMPLES(s->next);
        s->next %= 256;
    }
    s->second ^= 1U;
    if(s->second) return;
    const uint32_t a = s->count[0], b = s->count[1];
    const uint32_t more = a > b ? a : b, less = a > b ? b : a;
    const uint32_t full = s->half == HALF ? 16U : 64U;
    s->count[0] = s->count[1] = 0;
    const bool silent = more <= full / 8U;
    if(silent || less * 2U > more) {
        /* No bit. A 0 and then three busy halves are the end of frame. */
        const uint32_t last = s->bits - 1U;
        const bool end = !silent && s->bits % 8U == 1U &&
                         !(s->data[last / 8U] >> (last % 8U) & 1U);
        if(end) s->bits--;
        s->end = ended + SAMPLES(s->half);
        message_end(s, end);
        /* The rest of this burst must not pass for a start of frame. */
        s->burst = s->last;
        s->burst_gap = 0;
        s->burst_edges = 0;
        return;
    }
    if(less > full / 4U || more < full / 2U) s->ambiguous++;
    if(s->started)
        put_bits(s, b > a, 1U);
    else if(b > a)
        s->started = true;
    else
        message_end(s, false);
}

/* Halves that are over at this sample. */
static void tag_until(SniffPackedStream* s, uint32_t at) {
    while(s->state == StateTag && (int32_t)(at - s->origin) * 256 >= s->next)
        tag_half(s);
}

static void change(SniffPackedStream* s, uint32_t at, bool rising) {
    const uint32_t quiet = at - s->last;
    if(quiet > BURST_GAP) {
        if(s->state == StateIdle) tag_start(s, quiet);
        s->burst = at;
        s->burst_gap = quiet;
        s->burst_edges = 0;
    }
    s->burst_edges++;
    s->last = at;
    if(s->state == StateTag) {
        s->count[s->second]++;
        return;
    }
    if(!rising) {
        s->fall = at;
        return;
    }
    if(s->state == StateReader)
        reader_pause(s, at);
    else
        reader_start(s, at, s->rise, s->start);
    /* If the next pause shows that this was the first one, the command began here. */
    if(s->state == StateIdle) s->start = s->fall;
    s->rise = at;
}

static void feed_word(SniffPackedStream* s) {
    const uint32_t word = s->word, base = (uint32_t)s->bytes * 8U - 32U;
    uint32_t changes = word ^ (word >> 1 | (uint32_t)s->previous << 31);
    s->previous = word & 1U;
    while(changes) {
        const uint32_t bit = __builtin_clz(changes), at = base + bit;
        if(s->state != StateTag) {
            changes &= ~(0x80000000U >> bit);
            change(s, at, word & (0x80000000U >> bit));
            if(s->state == StateReader && s->burst_edges >= BURST_FOREIGN)
                message_end(s, false); /* a tag talks: the command is over */
            continue;
        }
        /* Whole stretches at once: a reply changes level 850000 times a second. */
        tag_until(s, at);
        if(s->state != StateTag) continue;
        if(at - s->last > BURST_GAP) {
            /* The subcarrier starts at a boundary: follow the tag's clock. */
            const int32_t left = s->next - (int32_t)(at - s->origin) * 256;
            const int32_t error = left < s->half / 2 ? -left : s->half - left;
            if(error < HALF / 3 && error > -HALF / 3) s->next += error / 8;
        }
        const int32_t end = (int32_t)(s->origin - base) + (s->next + 255) / 256;
        const uint32_t part = end <= 0 ? 0 : end < 32 ? changes & ~(UINT32_MAX >> end) : changes;
        if(!part) { /* the clock moved past this change: it belongs to the next half */
            tag_half(s);
            continue;
        }
        const uint32_t sum = s->count[s->second] + ones(part);
        s->count[s->second] = sum > 255U ? 255U : sum;
        s->last = base + 31U - __builtin_ctz(part);
        changes &= ~part;
    }
    tag_until(s, base + 32U);
    /* A command stops with its end of frame, or because it got lost. */
    if(s->state == StateReader &&
       (int32_t)(base + 32U - s->origin) * 256 > s->next + (s->slots + 1) * SLOT)
        message_end(s, false);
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
    if(s->state != StateIdle) message_end(s, false);
    /* Every message starts with a pattern of its own, so just look for the next one. */
    s->bytes = next_byte;
    s->last = s->rise = s->fall = (uint32_t)next_byte * 8U;
    s->burst_edges = s->burst_gap = 0;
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
    if(s->state != StateIdle) message_end(s, false);
    return !s->failed;
}

bool sniff_packed_stream_validate(SniffPackedStream* s) {
    return s && !s->failed && sniff_log_validate(s->log);
}
