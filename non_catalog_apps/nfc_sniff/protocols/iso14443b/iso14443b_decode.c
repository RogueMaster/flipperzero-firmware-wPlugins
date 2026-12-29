/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "sniff_packed_decode.h"
#include <string.h>

/* This plugin is much smaller than the 14443A one: speed costs no capture buffer. */
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("O2")
#endif

/* ISO 14443B live decoder at 106 kbit/s, behind the same functions as the 14443A one.
 *
 * Both sides send bytes like a serial port: a start bit 0, eight bits from the lowest, a
 * stop bit 1. A message begins with 10 to 11 bit times of 0 and 2 to 3 of 1, and ends
 * with 10 to 11 of 0. Only the way they put 0 and 1 on the air is different:
 *   Reader: a 0 is a field that is a little weaker. The receiver gives high for it.
 *   Card: a tone of 847.5 kHz, 8 periods for a bit. A 0 is the tone turned upside down.
 * After a tone the receiver may rest at high. The 0 that starts the next message of the
 * reader then cannot be told from the pause before it, so any longer high will do. */
#define ETU(n) ((uint32_t)((n) * 18.8791)) /* bit times in samples */

/* One turn of a 32 bit phase is one period of the tone: 0.42375 turns for a sample. */
#define TONE_STEP    0xB1EB851FU /* 4 samples, without the full turn */
#define TONE_CHANGES 22U /* in 32 samples: the tone has 27, a reader at most 2 */
#define TONE_WINDOW  4U /* times 4 samples: a little less than one bit */
#define TONE_WEAK    14000U /* a clear tone has about 33000 */
#define TONE_LOST    4U /* weak for longer than a turned tone can be */

typedef enum {
    StateIdle,
    StateStart, /* the 1 after the long 0 */
    StateBetween, /* two bytes */
    StateByte,
} State;

struct SniffPackedStream {
    SniffLog* log;
    SniffNativeStats* stats;
    uint64_t bytes;
    uint32_t word; /* the newest samples, up to 32 */
    uint8_t word_bytes;
    uint8_t state;
    uint8_t bit; /* of this byte, 0 is the start bit */
    uint8_t value;
    /* Sample numbers are 32 bits and wrap: compare differences only. */
    uint32_t last; /* newest change of the line */
    uint32_t burst; /* newest change after a pause */
    uint32_t start; /* of this message */
    uint32_t end; /* of the message before */
    uint32_t origin; /* start bit of this byte */
    uint16_t size;
    bool failed;
    bool previous;
    bool seeded; /* previous is known */
    /* The tone of a card */
    bool card;
    bool line; /* what it says now */
    uint8_t settle; /* steps until the window is full */
    bool locked; /* its phase is known */
    uint8_t weak;
    uint8_t at;
    uint32_t phase;
    int32_t before; /* the sum below, one step ago */
    int32_t re, im; /* sums over the window */
    int16_t part[TONE_WINDOW][2];
    uint8_t input[SNIFF_PACKED_FEED_BYTES];
    uint8_t data[SNIFF_LONG_FRAME_BYTES];
};
_Static_assert(
    sizeof(struct SniffPackedStream) <= SNIFF_PACKED_STREAM_WORK_BYTES,
    "ISO 14443B decoder does not fit in the workspace");

static void message_end(SniffPackedStream* s, bool complete) {
    const bool open = s->state == StateBetween || s->state == StateByte;
    s->state = StateIdle;
    if(!open) return;
    /* Nothing between start and end, or too little to be sure that it is a message */
    if(s->size < (complete ? 1U : 2U)) {
        s->stats->rejected++;
        return;
    }
    const uint64_t now = s->bytes * 8U; /* the end may lie a little ahead */
    const uint32_t end = complete ? s->origin + ETU(10) : s->last;
    /* In a damaged signal the end of one can look like the start of the next. */
    if((int32_t)(s->start - s->end) < 0 && s->end - s->start < ETU(5000)) s->start = s->end;
    s->end = end;
    const SniffLogView view = {
        .start = now - (int32_t)((uint32_t)now - s->start),
        .end = now - (int32_t)((uint32_t)now - end),
        .size = s->size,
        .bits = s->size * 8U,
        .direction = s->card ? 'C' : 'R',
        .truncated = !complete,
        .data = s->data};
    if(!sniff_log_append_data(s->log, &view)) {
        s->failed |= !s->log->full;
        return;
    }
    s->stats->partial_frames += view.truncated;
    if(s->card) {
        s->stats->card_frames++;
        if(view.size > s->stats->max_card_bytes) s->stats->max_card_bytes = view.size;
    } else
        s->stats->reader_frames++;
}

static void take_bit(SniffPackedStream* s, bool level) {
    const uint32_t bit = s->bit++;
    if(!bit) {
        if(level) s->state = s->size ? StateBetween : StateIdle; /* only a spike */
    } else if(bit <= 8U) {
        s->value = s->value >> 1 | level << 7;
    } else if(level) {
        if(s->size == sizeof(s->data)) {
            message_end(s, false);
            return;
        }
        s->data[s->size++] = s->value;
        s->state = StateBetween;
    } else {
        message_end(s, !s->value); /* ten 0 in a row are the regular end */
    }
}

/* The line stayed at this level up to this sample: take the bits whose middle has passed. */
static void steady_until(SniffPackedStream* s, uint32_t at, bool level) {
    while(s->state == StateByte) {
        const uint32_t middle = s->origin + ((s->bit * 2U + 1U) * 2416U + 128U) / 256U;
        if((int32_t)(at - middle) <= 0) return;
        take_bit(s, level);
    }
    if(s->state == StateBetween) {
        /* Up to 6 bit times are allowed between two bytes */
        if((int32_t)(at - s->origin) > (int32_t)ETU(18)) message_end(s, false);
    } else if(s->state == StateStart) {
        if((int32_t)(at - s->last) > (int32_t)ETU(4)) s->state = StateIdle;
    }
}

static void change(SniffPackedStream* s, uint32_t at, bool level) {
    steady_until(s, at, !level);
    const uint32_t run = at - s->last;
    s->last = at;
    if(s->state == StateIdle) {
        if(!level || run < ETU(9.4) || (s->card && run > ETU(11.8))) return;
        s->state = StateStart;
        s->size = 0;
        if(!s->card) s->start = at - (run < ETU(11.8) ? run : ETU(10));
    } else if(s->state != StateByte && !level) {
        if(s->state == StateStart) {
            if(run < ETU(1.5)) {
                s->state = StateIdle;
                return;
            }
            s->stats->regions++;
        }
        s->state = StateByte;
        s->origin = at;
        s->bit = 0;
    }
}

/* 127 * sin, 64 steps for a turn */
static const int8_t tone_sine[64] = {
    0,    12,   25,   37,   49,   60,   71,   81,  90,  98,  106,  112,  117,  122,  125,  126,
    127,  126,  125,  122,  117,  112,  106,  98,  90,  81,  71,   60,   49,   37,   25,   12,
    0,    -12,  -25,  -37,  -49,  -60,  -71,  -81, -90, -98, -106, -112, -117, -122, -125, -126,
    -127, -126, -125, -122, -117, -112, -106, -98, -90, -81, -71,  -60,  -49,  -37,  -25,  -12};

/* How much of the tone is in 4 samples, seen from the first of them: the sum of
 * 28 * cos and -28 * sin at each sample, plus for a high, minus for a low. */
#define TONE_RE(v) \
    (((v) & 8 ? 28 : -28) + ((v) & 4 ? -25 : 25) + ((v) & 2 ? 16 : -16) + ((v) & 1 ? -4 : 4))
#define TONE_IM(v) (((v) & 4 ? -13 : 13) + ((v) & 2 ? 23 : -23) + ((v) & 1 ? -28 : 28))
#define TONE(v)    {TONE_RE(v), TONE_IM(v)}
#define TONES(v)   TONE(v), TONE(v + 1), TONE(v + 2), TONE(v + 3)
static const int8_t tone_part[16][2] = {TONES(0), TONES(4), TONES(8), TONES(12)};

static uint32_t tone_size(const SniffPackedStream* s) {
    return (uint32_t)(s->re < 0 ? -s->re : s->re) + (uint32_t)(s->im < 0 ? -s->im : s->im);
}

static void tone_restart(SniffPackedStream* s) {
    memset(s->part, 0, sizeof(s->part));
    s->re = s->im = 0;
    s->settle = TONE_WINDOW;
    s->weak = 0;
}

static void tone_begin(SniffPackedStream* s, uint32_t start) {
    message_end(s, false);
    s->card = true;
    s->locked = false;
    s->line = true; /* a card starts with at least 10 bit times of 1 */
    s->start = start;
    s->last = start;
    s->phase = 0;
    tone_restart(s);
}

static void tone_end(SniffPackedStream* s, uint32_t at) {
    message_end(s, false);
    s->card = false;
    s->last = at;
}

/* The phase of the tone so far, which stands for a 1. */
static bool tone_lock(SniffPackedStream* s) {
    int32_t best = 0;
    uint32_t phase = 0;
    for(uint32_t i = 0; i < 64U; i++) {
        const int32_t sum = (s->re * tone_sine[(i + 16U) & 63U] + s->im * tone_sine[i]) / 127;
        if(sum > best) {
            best = sum;
            phase = i;
        }
    }
    if(best < (int32_t)TONE_WEAK * 3 / 2) return false;
    s->phase += phase << 26;
    s->locked = true;
    tone_restart(s);
    return true;
}

/* Four more samples. Compares the tone with the one the card started with. */
static void tone_step(SniffPackedStream* s, uint32_t samples, uint32_t at) {
    const uint32_t turn = s->phase >> 26;
    const int32_t sine = tone_sine[turn], cosine = tone_sine[(turn + 16U) & 63U];
    const int32_t x = tone_part[samples][0], y = tone_part[samples][1];
    const int32_t re = x * cosine + y * sine, im = y * cosine - x * sine;
    int16_t* part = s->part[s->at];
    s->at = (s->at + 1U) % TONE_WINDOW;
    s->re += re - part[0];
    s->im += im - part[1];
    part[0] = re;
    part[1] = im;
    s->phase += TONE_STEP;
    if(s->settle) {
        if(--s->settle) return;
        if(!s->locked) {
            if(!tone_lock(s)) tone_end(s, at);
            return;
        }
        s->before = s->re;
    }
    if(tone_size(s) < TONE_WEAK) {
        if(++s->weak >= TONE_LOST) {
            steady_until(s, at - TONE_WINDOW * 2U - 4U, s->line);
            tone_end(s, at);
            return;
        }
    } else {
        s->weak = 0;
        /* Follow the sender's clock: a little of the angle that is left */
        s->phase += (uint32_t)(s->re < 0 ? -s->im : s->im) << 10;
    }
    /* The window tells what the line was in its middle, half a window ago. */
    const uint32_t middle = at - TONE_WINDOW * 2U;
    const bool line = s->re > 0;
    if(line != s->line) {
        /* Between this step and the one before, where the sum went through zero */
        const uint32_t now = s->re < 0 ? -s->re : s->re;
        const uint32_t then = s->before < 0 ? -s->before : s->before;
        s->line = line;
        change(s, middle - 4U * now / (now + then + 1U), line);
    }
    s->before = s->re;
}

static uint32_t ones(uint32_t v) {
    v -= v >> 1 & 0x55555555U;
    v = (v & 0x33333333U) + (v >> 2 & 0x33333333U);
    return ((v + (v >> 4)) & 0x0F0F0F0FU) * 0x01010101U >> 24;
}

static void feed_word(SniffPackedStream* s) {
    const uint32_t word = s->word, base = (uint32_t)s->bytes * 8U - 32U;
    uint32_t changes = word ^ (word >> 1 | (uint32_t)s->previous << 31);
    s->previous = word & 1U;
    if(!s->card && changes && ones(changes) >= TONE_CHANGES)
        tone_begin(s, base - s->burst <= 32U ? s->burst : base + __builtin_clz(changes));
    if(s->card) {
        for(uint32_t i = 0; i < 8U && s->card; i++)
            tone_step(s, word >> (28U - 4U * i) & 15U, base + 4U * i + 4U);
        /* Bits are taken at each change and here: in every step would cost a quarter more */
        if(s->card) steady_until(s, base + 32U - TONE_WINDOW * 2U, s->line);
        return;
    }
    while(changes) {
        const uint32_t bit = __builtin_clz(changes), at = base + bit;
        changes &= ~(0x80000000U >> bit);
        if(at - s->last > 8U) s->burst = at;
        change(s, at, !(word & (0x80000000U >> bit)));
    }
    steady_until(s, base + 32U, !s->previous);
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
    /* Every message has a clear start, so just look for the next one. */
    s->card = false;
    s->bytes = next_byte;
    s->last = s->burst = (uint32_t)next_byte * 8U;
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
