#include "rd_shape.h"

#include <string.h>

#include "rd_hash.h"

#define PERCENT               100
/* A header must beat the longest other mark or space by this much. With
 * 25 percent jitter Sony's 2.4 ms header still beats its 1.2 ms marks by 20. */
#define HEADER_MARGIN_PERCENT 110
/* Two clusters 2:1 apart keep a 20 percent gap under 25 percent jitter, while
 * the values of a single jittered cluster sit far closer together. */
#define CLUSTER_GAP_PERCENT   115

/* Pulses [start, end) of the frame's data. */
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

static uint32_t duration_of(int32_t pulse) {
    return pulse < 0 ? (uint32_t)(-(int64_t)pulse) : (uint32_t)pulse;
}

static bool is_mark(int32_t pulse) {
    return pulse > 0;
}

static uint16_t clamp_u16(uint32_t value) {
    return value > UINT16_MAX ? UINT16_MAX : (uint16_t)value;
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

static uint32_t longest(const int32_t* pulses, Span span, bool marks) {
    uint32_t result = 0;
    for(uint16_t i = span.start; i < span.end; i++) {
        if(is_mark(pulses[i]) == marks && duration_of(pulses[i]) > result)
            result = duration_of(pulses[i]);
    }
    return result;
}

static bool clearly_longer(uint32_t first, uint32_t rest_longest) {
    return rest_longest > 0 &&
           (uint64_t)first * PERCENT > (uint64_t)rest_longest * HEADER_MARGIN_PERCENT;
}

static bool has_header(const int32_t* pulses, Span span) {
    if(span.end - span.start < 2) return false;
    const Span rest = {span.start + 2, span.end};
    return clearly_longer(duration_of(pulses[span.start]), longest(pulses, rest, true)) ||
           clearly_longer(duration_of(pulses[span.start + 1]), longest(pulses, rest, false));
}

static Clusters cluster(const int32_t* pulses, Span span, bool marks) {
    uint32_t low = UINT32_MAX;
    uint32_t high = 0;
    for(uint16_t i = span.start; i < span.end; i++) {
        if(is_mark(pulses[i]) != marks) continue;
        const uint32_t value = duration_of(pulses[i]);
        if(value < low) low = value;
        if(value > high) high = value;
    }
    Clusters clusters = {0};
    if(high == 0) return clusters;
    clusters.split = integer_sqrt((uint64_t)low * high);
    clusters.high_min = UINT32_MAX;
    for(uint16_t i = span.start; i < span.end; i++) {
        if(is_mark(pulses[i]) != marks) continue;
        const uint32_t value = duration_of(pulses[i]);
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

static RdCoding choose_coding(const Clusters* marks, const Clusters* spaces) {
    if(spaces->is_split && (!marks->is_split || wider_gap(spaces, marks))) return RdCodingDistance;
    if(marks->is_split) return RdCodingWidth;
    return RdCodingUnknown;
}

/* Reads one bit per mark: from the space after it (distance) or its own length
 * (width), hashing the bits as it goes. In distance coding the last mark has no
 * space and only ends the frame. */
static void read_bits(const int32_t* pulses, Span data, const Clusters* clusters, RdShape* shape) {
    const bool by_space = shape->coding == RdCodingDistance;
    uint32_t hash = rd_hash_byte(RD_HASH_START, (uint8_t)shape->coding);
    for(uint16_t i = data.start; i < data.end; i++) {
        if(!is_mark(pulses[i])) continue;
        const bool has_space = i + 1 < data.end;
        if(by_space && !has_space) break;
        const uint32_t measured = by_space ? duration_of(pulses[i + 1]) : duration_of(pulses[i]);
        const bool bit = measured > clusters->split;
        hash = rd_hash_byte(hash, bit);
        if(shape->bit_count < UINT16_MAX) shape->bit_count++;
    }
    shape->fingerprint = hash;
}

bool rd_shape_guess(const int32_t* pulses, uint16_t pulse_count, RdShape* shape) {
    memset(shape, 0, sizeof(*shape));
    Span data = {0, pulse_count};
    if(pulse_count == 0 || !is_mark(pulses[0])) return false;

    if(has_header(pulses, data)) {
        shape->header_mark_us = clamp_u16(duration_of(pulses[0]));
        shape->header_space_us = clamp_u16(duration_of(pulses[1]));
        data.start += 2;
    }

    const Clusters marks = cluster(pulses, data, true);
    const Clusters spaces = cluster(pulses, data, false);
    shape->coding = choose_coding(&marks, &spaces);
    if(shape->coding == RdCodingUnknown) return false;

    read_bits(pulses, data, shape->coding == RdCodingDistance ? &spaces : &marks, shape);
    if(shape->bit_count == 0) shape->coding = RdCodingUnknown;
    return shape->bit_count > 0;
}
