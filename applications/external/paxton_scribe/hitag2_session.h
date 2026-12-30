/**
 * @file hitag2_session.h
 * @brief Turns round after round of replies into a fob, or into a reason why there is none.
 *        No hardware in here, so test/ runs it on recordings.
 */
#pragma once

#include "hitag2_decode.h"
#include "paxton_fob.h"

// The replies of a round, in the order they are asked for. The two to the login are not among them:
// the receiver has not got used to the tag by then and never hears them.
#define HT2_REPLY_PAGE(page)     (2 * (page))
#define HT2_REPLY_INVERTED(page) (2 * (page) + 1)
#define HT2_REPLIES              (2 * PAXTON_PAGES)

typedef enum {
    Hitag2Reading,
    Hitag2Done,
    Hitag2TalksFirst, // a tag that sends its number by itself, so not a Paxton fob
} Hitag2State;

typedef struct {
    Ht2Reply reply[HT2_REPLIES];
    uint32_t reply_origin[HT2_REPLIES]; // timer time each wait began, 0 until its first edge
    uint32_t idle_edges; // heard while nothing was asked
} Hitag2Round;

typedef struct {
    Hitag2State state; // the first ending stands
    PaxtonFob fob; // the pages read so far, all of them from one fob
    bool heard; // a page came out, and the fob has not gone since. Noise very rarely makes one
    uint8_t pages; // how many came out in the last round

    // The last reading of each page, confirmed or not. Its UID shows when the fob is a new one
    PaxtonFob candidate;
    // Rounds in a row
    uint8_t rounds_enough;
    uint8_t rounds_talking;
    uint8_t rounds_empty;
} Hitag2Session;

/** Start with a session of all zeros and hand it every round. */
void hitag2_session_round(Hitag2Session* session, const Hitag2Round* round);
