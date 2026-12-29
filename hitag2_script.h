/**
 * @file hitag2_script.h
 * @brief What the reader sends in one round, and which reply an edge belongs to.
 *        No hardware in here, so test/ runs it on recordings.
 */
#pragma once

#include "hitag2_session.h"

// In carrier periods
#define HT2_REPLY_WAIT (1800) // a reply starts at about 230 and takes 1230
#define HT2_IDLE       (1000) // a Hitag 2 is silent here, a tag that talks by itself is not

// In script bytes. The last byte of a bit is the next gap and lasts 8 carrier periods, so a bit
// takes 22 or 28 carrier periods in all.
#define HT2_BIT0 (15)
#define HT2_BIT1 (21)

#define HT2_COMMAND_BITS (5 + 32 + HT2_REPLIES * 10)
#define HT2_SCRIPT_MAX \
    (1 + HT2_COMMAND_BITS * HT2_BIT1 + (2 + HT2_REPLIES) * HT2_REPLY_WAIT + HT2_IDLE)
_Static_assert(HT2_SCRIPT_MAX <= UINT16_MAX, "a position in the script has 16 bits");

/** A byte per timer period: its length in microseconds, minus 1. Most are one carrier period. A gap
 *  is one period 8 times as long, low after the usual 4 us. The login comes first, then the pages. */
typedef struct {
    uint8_t period[HT2_SCRIPT_MAX];
    uint16_t size;
    uint16_t reply_at[HT2_REPLIES]; // where the wait for each reply starts
    uint16_t pages_at; // a tag that is logged in can take the script from here again
} Hitag2Script;

typedef struct {
    uint32_t time_us;
    uint16_t position; // in the script
    bool rise;
} Hitag2Edge;

void hitag2_script_build(Hitag2Script* script);

/** Put an edge where it belongs in the round. */
void hitag2_script_sort(const Hitag2Script* script, Hitag2Round* round, const Hitag2Edge* edge);
