#include "hitag2_session.h"

#define IDLE_EDGES_STRANGER (6)
#define ROUNDS_STRANGER     (4)
#define ROUNDS_GONE         (8) // 2.5 s. The hints on the Read screen need 2 s with a fob there

// Page 2 is a key that password mode has no use for, so a fob that keeps it to itself is still
// read. The rest is the UID, the settings and the data.
#define PAGES_NEEDED      (PAXTON_ALL_PAGES & ~(1U << 2))
#define ROUNDS_FOR_OTHERS (6)

/** Decode every page of a round.
 *  @return the pages that came out, or none when they can't be a Paxton fob's */
static PaxtonFob session_decode(const Hitag2Round* round) {
    PaxtonFob reading = {0};
    for(size_t i = 0; i < PAXTON_PAGES; i++) {
        uint32_t value;
        if(ht2_decode_page(
               &round->reply[HT2_REPLY_PAGE(i)], &round->reply[HT2_REPLY_INVERTED(i)], &value)) {
            paxton_fob_set_page(&reading, i, value);
        }
    }

    // Page 1 is the password the tag has just accepted, so any other value means a bad round
    if(paxton_fob_knows(&reading, 1) && reading.page[1] != PAXTON_PASSWORD) return (PaxtonFob){0};
    return reading;
}

// A page counts once two readings in a row agree on it
static void session_accept(Hitag2Session* session, const PaxtonFob* reading) {
    PaxtonFob* fob = &session->fob;
    PaxtonFob* candidate = &session->candidate;

    // The UID says whose pages these are. Without it they could be another fob's, and a new one
    // starts over: two fobs mixed together would look like a good one.
    if(!paxton_fob_knows(reading, 0)) return;
    if(candidate->page[0] != reading->page[0]) {
        *fob = (PaxtonFob){0};
        *candidate = (PaxtonFob){0};
    }

    for(size_t i = 0; i < PAXTON_PAGES; i++) {
        if(!paxton_fob_knows(reading, i)) continue;

        const uint32_t value = reading->page[i];
        if(paxton_fob_knows(candidate, i) && candidate->page[i] == value) {
            paxton_fob_set_page(fob, i, value);
        }
        paxton_fob_set_page(candidate, i, value);
    }

    // Only a tag that took the password answers a read, whether it shows page 1 or not
    if(fob->known) paxton_fob_set_page(fob, 1, PAXTON_PASSWORD);
}

void hitag2_session_round(Hitag2Session* session, const Hitag2Round* round) {
    if(session->state != Hitag2Reading) return;

    const PaxtonFob reading = session_decode(round);
    session->pages = paxton_fob_page_count(&reading);
    session_accept(session, &reading);

    const bool all = session->fob.known == PAXTON_ALL_PAGES;
    const bool enough = (session->fob.known & PAGES_NEEDED) == PAGES_NEEDED;
    const bool empty = !reading.known;
    if(!empty) session->heard = true;
    // One page is proof enough of a Paxton fob, whatever else is heard
    const bool talking = !session->heard && round->idle_edges >= IDLE_EDGES_STRANGER;

    // None can overflow: each one ends the session or starts over long before
    session->rounds_enough = enough ? session->rounds_enough + 1 : 0;
    session->rounds_empty = empty ? session->rounds_empty + 1 : 0;
    session->rounds_talking = talking ? session->rounds_talking + 1 : 0;

    if(all || session->rounds_enough > ROUNDS_FOR_OTHERS) {
        session->state = Hitag2Done;
    } else if(session->rounds_talking >= ROUNDS_STRANGER) {
        session->state = Hitag2TalksFirst;
    } else if(session->rounds_empty >= ROUNDS_GONE) {
        session->fob = session->candidate = (PaxtonFob){0};
        session->heard = false;
        session->rounds_empty = 0;
    }
}
