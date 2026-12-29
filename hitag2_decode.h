/**
 * @file hitag2_decode.h
 * @brief Turns the edges of a Hitag 2 tag's replies into page values. No hardware, so it also runs
 *        on a PC (see test/).
 *
 * The Flipper's receiver smooths a 4 kbit Manchester reply so much that only one thing is always
 * visible: a long low, two half bits, where the data goes from 1 to 0. A change from 0 to 1 leaves
 * no mark. So every page is read twice, as it is and inverted: the first read shows the changes to
 * 0, the second the changes to 1. The two must alternate, which also catches a bad read.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define HT2_T0_US (8) // one carrier period

#define HT2_EVENTS_MAX (84) // 37 bits make 74 edges at most

/** The edges of one reply, by time since the command ended. */
typedef struct {
    uint16_t event[HT2_EVENTS_MAX]; // microseconds, the top bit set for a rise
    uint8_t count; // over HT2_EVENTS_MAX when there were too many
} Ht2Reply;

/** Add one edge. The first 0.8 ms are ignored: a tag is still silent, and our own gap is not. */
void ht2_reply_add(Ht2Reply* reply, uint32_t time_us, bool rise);

/** Put a page together from its two reads.
 *  @return false when they do not fit together, and page is left alone */
bool ht2_decode_page(const Ht2Reply* normal, const Ht2Reply* inverted, uint32_t* page);
