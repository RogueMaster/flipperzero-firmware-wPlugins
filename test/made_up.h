// What the tests of the reading share: commands read back as a tag does, and made-up replies.
#pragma once

#include "../hitag2_script.h"

#include <stdlib.h>
#include <string.h>

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define COMMANDS (2 + HT2_REPLIES) // the login takes two

/** Like rand(), but the same numbers on every PC. */
static int roll(void) {
    static uint32_t x = 2463534242;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return x >> 1;
}

typedef struct {
    int count;
    uint64_t command[COMMANDS + 1]; // with a 1 on top, so that leading zeros count
    uint16_t reply_at[COMMANDS + 1];
    int bits;
    uint8_t bit_length[400]; // in script bytes
} Commands;

static bool is_gap(uint8_t period) {
    return period > 20; // a carrier period is 7, a gap 63
}

static size_t first_gap(const uint8_t* period) {
    size_t i = 0;
    while(!is_gap(period[i]))
        i++;
    return i;
}

/** Read the commands back from a script, as a tag does: a bit is the time between two gaps. */
static Commands read_commands(const uint8_t* period, size_t size) {
    Commands c = {0};
    uint64_t bits = 0;
    size_t gap = first_gap(period);
    for(size_t i = gap + 1; i <= size; i++) {
        const bool wait = i - gap > 1000; // nothing but a reply takes this long
        if(wait && bits && c.count <= COMMANDS) {
            c.reply_at[c.count] = gap + 1;
            c.command[c.count++] = bits;
            bits = 0;
        }
        if(i == size || !is_gap(period[i])) continue;
        if(!wait && c.bits < COUNT(c.bit_length)) {
            bits = (bits ? bits : 1) << 1 | (i - gap > 18);
            c.bit_length[c.bits++] = i - gap;
        }
        gap = i;
    }
    return c;
}

static int spread(int jitter) {
    return jitter ? roll() % (2 * jitter + 1) - jitter : 0;
}

/** A reply as the receiver shows it. @param narrow the width of a short low, 0 when it is not seen */
static void make_reply(Ht2Reply* reply, uint32_t word, int delay, int narrow, int jitter) {
    memset(reply, 0, sizeof(*reply));
    uint8_t bit[37];
    for(int i = 0; i < 37; i++)
        bit[i] = i < 5 ? 1 : word >> (36 - i) & 1;

    ht2_reply_add(reply, delay + spread(jitter), true);
    for(int i = 0; i < 37; i++) {
        const int start = delay + 256 * i;
        const int next = i < 36 ? bit[i + 1] : -1;
        // low halves: the second of a 1, the first of a 0
        if(!bit[i] && !bit[i - 1] && narrow) {
            ht2_reply_add(reply, start + 160 - narrow + spread(jitter / 4), false);
            ht2_reply_add(reply, start + 160 + spread(jitter / 4), true);
        }
        if(bit[i] && next == 0) {
            ht2_reply_add(reply, start + 288 - narrow + spread(jitter), false);
            ht2_reply_add(reply, start + 416 + spread(jitter), true);
        } else if(bit[i] && next == 1 && narrow) {
            ht2_reply_add(reply, start + 288 - narrow + spread(jitter / 4), false);
            ht2_reply_add(reply, start + 288 + spread(jitter / 4), true);
        }
    }
    ht2_reply_add(reply, delay + 256 * 37 + (bit[36] ? 0 : 120) + spread(jitter), false);
}
