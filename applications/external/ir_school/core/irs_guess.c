#include "irs_guess.h"

#include <string.h>

#include "irs_frame.h"
#include "irs_signal.h"

#define PERCENT               100
/* A header must beat the longest other mark or space by this much. With
 * 25 percent jitter Sony's 2.4 ms header still beats its 1.2 ms marks by 20. */
#define HEADER_MARGIN_PERCENT 110
/* Two clusters 2:1 apart keep a 20 percent gap under 25 percent jitter, while
 * the values of a single jittered cluster sit far closer together. */
#define CLUSTER_GAP_PERCENT   115

/* Pulses [start, end) of one frame. */
typedef struct {
    uint16_t start;
    uint16_t end;
} Span;

/* Mark or space lengths split in two at the geometric mean of the extremes. */
typedef struct {
    uint32_t split; /* values above it are long */
    uint32_t low_max;
    uint32_t high_min;
    bool is_split; /* both sides hold values and a clear gap lies between them */
} Clusters;

/* Running sums for the average cell of a 0 and of a 1. */
typedef struct {
    uint32_t mark_sum[2];
    uint16_t mark_count[2];
    uint32_t space_sum[2];
    uint16_t space_count[2];
} CellSums;

static uint32_t duration_of(int32_t pulse) {
    return pulse < 0 ? (uint32_t)(-(int64_t)pulse) : (uint32_t)pulse;
}

static bool is_mark(int32_t pulse) {
    return pulse > 0;
}

static uint16_t clamp_u16(uint32_t value) {
    return value > UINT16_MAX ? UINT16_MAX : (uint16_t)value;
}

static int16_t clamp_i16(uint32_t value) {
    return value > INT16_MAX ? INT16_MAX : (int16_t)value;
}

static uint32_t integer_sqrt(uint64_t value) {
    uint64_t root = value;
    uint64_t next = (root + 1) / 2;
    while(next < root) {
        root = next;
        next = (root + value / root) / 2;
    }
    return (uint32_t)root;
}

static uint16_t next_mark(const IrsCapture* capture, uint16_t from) {
    while(from < capture->pulse_count && !is_mark(capture->pulses[from]))
        from++;
    return from;
}

static Span first_frame(const IrsCapture* capture) {
    Span span = {next_mark(capture, 0), 0};
    span.end = span.start;
    while(span.end < capture->pulse_count && !irs_is_frame_gap(capture->pulses[span.end]))
        span.end++;
    return span;
}

static uint16_t count_frames(const IrsCapture* capture) {
    uint16_t frames = 0;
    bool in_frame = false;
    for(uint16_t i = 0; i < capture->pulse_count; i++) {
        const int32_t pulse = capture->pulses[i];
        if(is_mark(pulse) && !in_frame) frames++;
        if(is_mark(pulse)) in_frame = true;
        if(irs_is_frame_gap(pulse)) in_frame = false;
    }
    return frames;
}

static uint32_t longest(const IrsCapture* capture, Span span, bool marks) {
    uint32_t result = 0;
    for(uint16_t i = span.start; i < span.end; i++) {
        const int32_t pulse = capture->pulses[i];
        if(is_mark(pulse) == marks && duration_of(pulse) > result) result = duration_of(pulse);
    }
    return result;
}

static bool clearly_longer(uint32_t first, uint32_t rest_longest) {
    return rest_longest > 0 &&
           (uint64_t)first * PERCENT > (uint64_t)rest_longest * HEADER_MARGIN_PERCENT;
}

static bool has_header(const IrsCapture* capture, Span span) {
    if(span.end - span.start < 2) return false;
    const Span rest = {span.start + 2, span.end};
    const uint32_t mark = duration_of(capture->pulses[span.start]);
    const uint32_t space = duration_of(capture->pulses[span.start + 1]);
    return clearly_longer(mark, longest(capture, rest, true)) ||
           clearly_longer(space, longest(capture, rest, false));
}

static Clusters cluster(const IrsCapture* capture, Span span, bool marks) {
    uint32_t low = UINT32_MAX;
    uint32_t high = 0;
    for(uint16_t i = span.start; i < span.end; i++) {
        if(is_mark(capture->pulses[i]) != marks) continue;
        const uint32_t value = duration_of(capture->pulses[i]);
        if(value < low) low = value;
        if(value > high) high = value;
    }
    Clusters clusters = {0};
    if(high == 0) return clusters;
    clusters.split = integer_sqrt((uint64_t)low * high);
    clusters.high_min = UINT32_MAX;
    for(uint16_t i = span.start; i < span.end; i++) {
        if(is_mark(capture->pulses[i]) != marks) continue;
        const uint32_t value = duration_of(capture->pulses[i]);
        if(value <= clusters.split && value > clusters.low_max) clusters.low_max = value;
        if(value > clusters.split && value < clusters.high_min) clusters.high_min = value;
    }
    clusters.is_split = clusters.low_max > 0 && clusters.high_min != UINT32_MAX &&
                        (uint64_t)clusters.high_min * PERCENT >=
                            (uint64_t)clusters.low_max * CLUSTER_GAP_PERCENT;
    return clusters;
}

/* The wider gap between clusters wins when both marks and spaces look split. */
static bool wider_gap(const Clusters* a, const Clusters* b) {
    return (uint64_t)a->high_min * b->low_max >= (uint64_t)b->high_min * a->low_max;
}

static IrsCoding choose_coding(const Clusters* marks, const Clusters* spaces) {
    if(spaces->is_split && (!marks->is_split || wider_gap(spaces, marks)))
        return IrsCodingDistance;
    if(marks->is_split) return IrsCodingWidth;
    return IrsCodingUnknown;
}

static void add_cell(CellSums* sums, bool bit, uint32_t mark, const int32_t* space) {
    sums->mark_sum[bit] += mark;
    sums->mark_count[bit]++;
    if(space) {
        sums->space_sum[bit] += duration_of(*space);
        sums->space_count[bit]++;
    }
}

static uint32_t average(uint32_t sum, uint16_t count) {
    return count ? (sum + count / 2) / count : 0;
}

static IrsBitShape shape_of(const CellSums* sums, bool bit) {
    return (IrsBitShape){
        clamp_i16(average(sums->mark_sum[bit], sums->mark_count[bit])),
        (int16_t)-clamp_i16(average(sums->space_sum[bit], sums->space_count[bit])),
    };
}

/* Reads one bit per mark: from the space after it (distance) or its own length
 * (width). In distance coding the last mark has no space and only ends the frame. */
static void
    read_bits(const IrsCapture* capture, Span data, const Clusters* clusters, IrsGuess* guess) {
    CellSums sums = {0};
    const bool by_space = guess->wire.coding == IrsCodingDistance;
    for(uint16_t i = data.start; i < data.end; i++) {
        if(!is_mark(capture->pulses[i])) continue;
        const uint32_t mark = duration_of(capture->pulses[i]);
        const int32_t* space = i + 1 < data.end ? &capture->pulses[i + 1] : NULL;
        if(by_space && !space) break;
        const bool bit = by_space ? duration_of(*space) > clusters->split : mark > clusters->split;
        if(!irs_wire_append(&guess->wire, bit)) {
            guess->is_cut_short = true;
            break;
        }
        add_cell(&sums, bit, mark, space);
    }
    guess->zero = shape_of(&sums, false);
    guess->one = shape_of(&sums, true);
}

bool irs_guess(const IrsCapture* capture, IrsGuess* guess) {
    memset(guess, 0, sizeof(*guess));
    guess->frame_count = count_frames(capture);
    if(guess->frame_count == 0) return false;

    Span data = first_frame(capture);
    if(has_header(capture, data)) {
        guess->wire.header_mark_us = clamp_u16(duration_of(capture->pulses[data.start]));
        guess->wire.header_space_us = clamp_u16(duration_of(capture->pulses[data.start + 1]));
        data.start += 2;
    }

    const Clusters marks = cluster(capture, data, true);
    const Clusters spaces = cluster(capture, data, false);
    guess->wire.coding = choose_coding(&marks, &spaces);
    if(guess->wire.coding == IrsCodingUnknown) return false;

    read_bits(capture, data, guess->wire.coding == IrsCodingDistance ? &spaces : &marks, guess);
    if(guess->wire.bit_count == 0) guess->wire.coding = IrsCodingUnknown;
    return guess->wire.bit_count > 0;
}
