#include "hitag2_decode.h"

#define RISE_BIT  (0x8000U)
#define TIME_MASK (0x7FFFU)

#define QUIET_US (100 * HT2_T0_US)

#define BIT_US       (32 * HT2_T0_US)
#define HALF_BIT_US  (BIT_US / 2)
#define START_BITS   (5)
#define DATA_BITS    (32)
#define TOLERANCE_US (BIT_US * 3 / 10)

// A long low is one half bit wider than any other low, whatever the coupling does to both.
#define LONG_LOW_MARGIN_US (HALF_BIT_US / 2)
#define UNCLEAR_LOW_US     (HALF_BIT_US / 8) // this close to the limit it could be either
#define LOW_MAX_US         (40 * HT2_T0_US)

// 37 bits, give or take what the receiver does: the recordings show 36.8 to 38.7. The rest is
// margin.
#define WHOLE_MIN_US (35 * BIT_US)
#define WHOLE_MAX_US (40 * BIT_US)

// From the bit clock to the end of the frame: 37 bits after a last 1, almost half a bit more after
// a 0. This is between the two.
#define END_OFFSET_US (37 * BIT_US + BIT_US / 4)
#define END_CLEAR_US  (5 * HT2_T0_US)

void ht2_reply_add(Ht2Reply* reply, uint32_t time_us, bool rise) {
    if(time_us < QUIET_US || time_us > TIME_MASK) return;
    if(reply->count < HT2_EVENTS_MAX) {
        reply->event[reply->count] = (uint16_t)time_us | (rise ? RISE_BIT : 0);
    }
    if(reply->count <= HT2_EVENTS_MAX) reply->count++;
}

// The whole number of bits closest to a time
static int32_t nearest_bit(int32_t time_us) {
    const int32_t ahead = 64; // keeps the dividend positive, so the division rounds down
    return (time_us + HALF_BIT_US + ahead * BIT_US) / BIT_US - ahead;
}

static bool is_rise(const Ht2Reply* reply, size_t i) {
    return reply->event[i] & RISE_BIT;
}

static int32_t time_of(const Ht2Reply* reply, size_t i) {
    return reply->event[i] & TIME_MASK;
}

// The reply runs from the first rise to the last fall.
static bool reply_frame(const Ht2Reply* reply, size_t* first, size_t* last) {
    if(reply->count > HT2_EVENTS_MAX || reply->count < 2) return false;

    size_t start = 0;
    size_t end = reply->count - 1;
    while(start < end && !is_rise(reply, start))
        start++;
    while(end > start && is_rise(reply, end))
        end--;
    if(start >= end) return false;

    const int32_t length = time_of(reply, end) - time_of(reply, start);
    if(length < WHOLE_MIN_US || length > WHOLE_MAX_US) return false;

    *first = start;
    *last = end;
    return true;
}

// How long the signal stays low from this fall, or 0 when it is not the start of a low.
static int32_t low_width(const Ht2Reply* reply, size_t i) {
    if(is_rise(reply, i) || !is_rise(reply, i + 1)) return 0;
    return time_of(reply, i + 1) - time_of(reply, i);
}

static int32_t widest_low(const Ht2Reply* reply) {
    size_t first, last;
    if(!reply_frame(reply, &first, &last)) return 0;

    int32_t widest = 0;
    for(size_t i = first; i < last; i++) {
        const int32_t width = low_width(reply, i);
        if(width > widest) widest = width;
    }
    return widest;
}

/** Where the word goes from 1 to 0, one bit per data bit, the first one on top. The start of frame
 *  is all ones, so a word that begins with 0 has a change at its first bit.
 *  @param shortest the narrowest low that counts as long
 *  @param end how long after the bit clock the reply ends, when there is a change to clock it by
 *  @return false when the reply is not whole or a low is too close to call */
static bool
    reply_changes(const Ht2Reply* reply, int32_t shortest, uint32_t* changes, int32_t* end) {
    size_t first, last;
    if(!reply_frame(reply, &first, &last)) return false;

    // All of these falls are whole bits apart, so together they give the bit clock.
    int32_t reference = -1;
    int32_t drift = 0;
    int32_t count = 0;
    for(size_t i = first; i < last; i++) {
        const int32_t width = low_width(reply, i);
        if(width > shortest - UNCLEAR_LOW_US && width < shortest + UNCLEAR_LOW_US) return false;
        if(width < shortest) continue;
        if(reference < 0) reference = time_of(reply, i);
        const int32_t offset = time_of(reply, i) - reference;
        drift += offset - nearest_bit(offset) * BIT_US;
        count++;
    }

    *changes = 0;
    if(count == 0) return true;

    // The end of the frame says which bit is which
    int32_t clock = reference + drift / count;
    clock += nearest_bit(time_of(reply, last) - clock - END_OFFSET_US) * BIT_US;
    *end = time_of(reply, last) - clock;

    for(size_t i = first; i < last; i++) {
        if(low_width(reply, i) < shortest) continue;

        const int32_t since = time_of(reply, i) - clock;
        const int32_t bit = nearest_bit(since);
        const int32_t error = since - bit * BIT_US;
        if(error > TOLERANCE_US || error < -TOLERANCE_US) return false;
        if(bit < START_BITS || bit >= START_BITS + DATA_BITS) return false;

        const uint32_t mask = 1UL << (START_BITS + DATA_BITS - 1 - bit);
        if(*changes & mask) return false;
        *changes |= mask;
    }
    return true;
}

bool ht2_decode_page(const Ht2Reply* normal, const Ht2Reply* inverted, uint32_t* page) {
    // One of the two reads always has a long low: the start of frame is ones, and the first data
    // bit is 0 in one of them. The receiver drifts, so the pair is judged by its own widest.
    const int32_t widest_normal = widest_low(normal);
    const int32_t widest_inverted = widest_low(inverted);
    const int32_t widest = widest_normal > widest_inverted ? widest_normal : widest_inverted;
    if(widest <= LONG_LOW_MARGIN_US || widest > LOW_MAX_US) return false;

    const int32_t shortest = widest - LONG_LOW_MARGIN_US;
    uint32_t to_zero, to_one;
    int32_t end_normal, end_inverted;
    if(!reply_changes(normal, shortest, &to_zero, &end_normal)) return false;
    if(!reply_changes(inverted, shortest, &to_one, &end_inverted)) return false;

    // A bit never shows up in both reads, and the first one always shows up in one of them
    const uint32_t first_bit = 1UL << (DATA_BITS - 1);
    const uint32_t changes = to_zero | to_one;
    if((to_zero & to_one) || !(changes & first_bit)) return false;

    bool bit = to_zero & first_bit; // the opposite of the first bit, so that one is a change too
    uint32_t word = 0;
    for(uint32_t mask = first_bit; mask; mask >>= 1) {
        if(changes & mask) {
            const bool one = to_one & mask;
            if(bit == one) return false; // the two reads must take turns
            bit = one;
        }
        if(bit) word |= mask;
    }

    // Nothing follows the last change to contradict it if it was missed, but a reply that ends
    // with a 0 is longer, and exactly one of the two does.
    if(to_zero && to_one) {
        const int32_t longer = end_normal - end_inverted;
        if(bit ? longer > END_CLEAR_US : longer < -END_CLEAR_US) return false;
    }

    *page = word;
    return true;
}
