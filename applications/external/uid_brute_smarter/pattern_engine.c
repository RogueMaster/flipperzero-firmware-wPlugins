/*
 * Copyright (c) 2024, UID Brute Smarter Contributors
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice, this
 *    list of conditions and the following disclaimer.
 *
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 *    this list of conditions and the following disclaimer in the documentation
 *    and/or other materials provided with the distribution.
 *
 * 3. Neither the name of the copyright holder nor the names of its
 *    contributors may be used to endorse or promote products derived from
 *    this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
 * CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
 * OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include "pattern_engine.h"

// Include furi.h only when not in unit test mode
#ifndef UNIT_TEST
#include <furi.h>
#else
// Mock furi functionality for unit tests
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#define FURI_LOG_E(tag, ...)   (void)(tag)
#define FURI_LOG_W(tag, ...)   (void)(tag)
#define FURI_LOG_D(tag, ...)   (void)(tag)
#define FURI_LOG_I(tag, ...)   (void)(tag)
#define furi_assert(condition) (void)(condition)
#define MIN(a, b)              ((a) < (b) ? (a) : (b))
#endif

#include <string.h>

#define TAG                     "PatternEngine"
#define MAX_RANGE_SIZE          1000u
#define DEFAULT_RANGE_EXPANSION 256u
// Largest step the +K detector will accept; beyond this a step is almost
// certainly noise and the search should fall through to bitmask/unknown.
#define MAX_INCK_STEP           0x100000u
// Largest decimal value representable in 8 BCD nibbles (0x99999999 packed).
#define BCD_MAX_DECIMAL         99999999u

// ---------------------------------------------------------------------------
// Small arithmetic helpers
// ---------------------------------------------------------------------------

static uint32_t pattern_engine_gcd(uint32_t a, uint32_t b) {
    while(b != 0) {
        uint32_t t = a % b;
        a = b;
        b = t;
    }
    return a;
}

static uint32_t pattern_engine_bswap32(uint32_t v) {
    return ((v & 0x000000FFu) << 24) | ((v & 0x0000FF00u) << 8) | ((v & 0x00FF0000u) >> 8) |
           ((v & 0xFF000000u) >> 24);
}

static uint8_t pattern_engine_popcount32(uint32_t v) {
    uint8_t c = 0;
    while(v) {
        v &= v - 1u;
        c++;
    }
    return c;
}

// All 8 nibbles in range 0..9 (valid packed BCD)?
static bool pattern_engine_is_bcd(uint32_t v) {
    for(uint8_t i = 0; i < 8; i++) {
        if(((v >> (i * 4)) & 0xFu) > 9u) {
            return false;
        }
    }
    return true;
}

// Packed BCD (0x12345678) -> decimal value (12345678).
static uint32_t pattern_engine_bcd_decode(uint32_t v) {
    uint32_t result = 0;
    uint32_t scale = 1;
    for(uint8_t i = 0; i < 8; i++) {
        result += ((v >> (i * 4)) & 0xFu) * scale;
        scale *= 10u;
    }
    return result;
}

// Decimal value -> packed BCD, saturating at 99999999.
static uint32_t pattern_engine_bcd_encode(uint32_t dec) {
    if(dec > BCD_MAX_DECIMAL) {
        dec = BCD_MAX_DECIMAL;
    }
    uint32_t result = 0;
    for(uint8_t i = 0; i < 8; i++) {
        result |= (dec % 10u) << (i * 4);
        dec /= 10u;
    }
    return result;
}

static void pattern_engine_sort_uids(uint32_t* arr, uint8_t count) {
    for(uint8_t i = 1; i < count; i++) {
        uint32_t key = arr[i];
        uint8_t j = i;
        while(j > 0 && arr[j - 1] > key) {
            arr[j] = arr[j - 1];
            j--;
        }
        arr[j] = key;
    }
}

// Binomial coefficient C(n, k), saturated to avoid overflow. Any value larger
// than a candidate index we ever compare against is clamped to a sentinel; this
// keeps comparisons correct because real ranks stay well below MAX_RANGE_SIZE.
#define BINOM_SAT 0x40000000u
static uint32_t pattern_engine_binom(uint32_t n, uint32_t k) {
    if(k > n) return 0;
    if(k > n - k) k = n - k;
    uint64_t result = 1;
    for(uint32_t i = 1; i <= k; i++) {
        result = result * (n - k + i) / i;
        if(result >= BINOM_SAT) return BINOM_SAT;
    }
    return (uint32_t)result;
}

// Clamp `end` so the lattice start, start+step, ... end spans at most
// MAX_RANGE_SIZE points and never leaves [start, domain_max]. The arithmetic is
// done in uint64 so it stays correct for any step/domain combination.
static uint32_t
    pattern_engine_cap_end(uint32_t start, uint32_t end, uint32_t step, uint32_t domain_max) {
    if(step == 0) step = 1;
    if(end > domain_max) end = domain_max;
    if(end < start) return start;
    uint64_t count = ((uint64_t)end - (uint64_t)start) / step + 1u;
    if(count <= MAX_RANGE_SIZE) {
        return end;
    }
    uint64_t capped = (uint64_t)start + (uint64_t)(MAX_RANGE_SIZE - 1u) * step;
    if(capped > domain_max) {
        uint64_t size = ((uint64_t)domain_max - start) / step + 1u;
        capped = (uint64_t)start + (size - 1u) * step;
    }
    return (uint32_t)capped;
}

// ---------------------------------------------------------------------------
// UID extraction
// ---------------------------------------------------------------------------

bool pattern_engine_extract_uid(
    const uint8_t* raw_uid,
    uint8_t uid_len,
    uint32_t* uid_out,
    uint8_t prefix_out[3]) {
    if(!raw_uid || !uid_out) {
        return false;
    }
    if(uid_len != 4 && uid_len != 7) {
        return false;
    }

    uint8_t start_idx = 0;
    if(uid_len == 7) {
        start_idx = 3;
        if(prefix_out) {
            memcpy(prefix_out, raw_uid, 3);
        }
    } else if(prefix_out) {
        memset(prefix_out, 0, 3);
    }

    uint32_t uid = 0;
    for(uint8_t i = start_idx; i < uid_len; i++) {
        uid = (uid << 8) | (uint32_t)raw_uid[i];
    }

    if(uid == 0x00000000u || uid == 0xFFFFFFFFu) {
        return false;
    }

    *uid_out = uid;
    return true;
}

// ---------------------------------------------------------------------------
// Candidate ordering (shared by uid_at and build_range)
// ---------------------------------------------------------------------------

// Map a domain value (start_uid + pos*step) to the emitted raw UID.
static uint32_t pattern_engine_domain_to_uid(PatternType type, uint32_t domain) {
    switch(type) {
    case PatternLeInc:
        return pattern_engine_bswap32(domain);
    case PatternBcd:
        return pattern_engine_bcd_encode(domain);
    default:
        return domain;
    }
}

// Inverse of the above: raw UID -> domain value.
static uint32_t pattern_engine_uid_to_domain(PatternType type, uint32_t uid) {
    switch(type) {
    case PatternLeInc:
        return pattern_engine_bswap32(uid);
    case PatternBcd:
        return pattern_engine_bcd_decode(uid);
    default:
        return uid;
    }
}

// Full position count of a linear pattern, capped at MAX_RANGE_SIZE.
static uint32_t pattern_engine_linear_n(const PatternResult* result) {
    uint32_t step = (result->step == 0) ? 1u : result->step;
    if(result->end_uid < result->start_uid) {
        return 1;
    }
    uint64_t n = ((uint64_t)result->end_uid - (uint64_t)result->start_uid) / step + 1u;
    if(n > MAX_RANGE_SIZE) n = MAX_RANGE_SIZE;
    return (uint32_t)n;
}

// Collect the distinct, sorted sample positions that fall inside [0, N).
static uint8_t pattern_engine_linear_sample_positions(
    const PatternResult* result,
    uint32_t n,
    uint32_t* positions_out) {
    uint32_t step = (result->step == 0) ? 1u : result->step;
    uint8_t m = 0;
    for(uint8_t i = 0; i < result->sample_count; i++) {
        uint32_t d = pattern_engine_uid_to_domain(result->type, result->samples[i]);
        if(d < result->start_uid) continue;
        uint32_t off = d - result->start_uid;
        if(off % step != 0) continue;
        uint32_t pos = off / step;
        if(pos >= n) continue;
        // skip duplicates, then insertion-sort into place
        bool dup = false;
        for(uint8_t k = 0; k < m; k++) {
            if(positions_out[k] == pos) {
                dup = true;
                break;
            }
        }
        if(dup) continue;
        uint8_t j = m;
        while(j > 0 && positions_out[j - 1] > pos) {
            positions_out[j] = positions_out[j - 1];
            j--;
        }
        positions_out[j] = pos;
        m++;
    }
    return m;
}

// Gaps-first, then alternating-outward ordering over [0, N) with the sample
// positions sp[0..m-1] (sorted, distinct, m>=1) removed. index in [0, N-m).
static uint32_t
    pattern_engine_linear_order(uint32_t index, uint32_t n, const uint32_t* sp, uint8_t m) {
    uint32_t lo = sp[0];
    uint32_t hi = sp[m - 1];

    uint32_t interior = (hi > lo + 1u) ? (hi - lo - 1u) : 0u;
    uint32_t interior_samples = (m >= 2u) ? (uint32_t)(m - 2u) : 0u;
    uint32_t a = (interior > interior_samples) ? (interior - interior_samples) : 0u;

    if(index < a) {
        // index-th non-sample position strictly between lo and hi
        uint32_t pos = lo + 1u + index;
        for(uint8_t j = 1; j + 1u < m; j++) {
            if(sp[j] <= pos) pos++;
        }
        return pos;
    }

    uint32_t o = index - a;
    uint32_t below = lo; // positions lo-1 .. 0
    uint32_t above = (n - 1u) - hi; // positions hi+1 .. n-1
    uint32_t mn = (below < above) ? below : above;

    if(o < 2u * mn) {
        uint32_t d = o / 2u + 1u;
        return (o % 2u == 0u) ? (lo - d) : (hi + d);
    }
    uint32_t rem = o - 2u * mn;
    uint32_t d = mn + 1u + rem;
    return (below > above) ? (lo - d) : (hi + d);
}

// Rank of a combination value `combo` (bits over v slots) in ascending-Hamming
// order: (popcount ascending, then ascending numeric value via the combinatorial
// number system / colex ranking).
static uint32_t pattern_engine_hamming_rank(uint32_t combo, uint8_t v) {
    uint8_t p = pattern_engine_popcount32(combo);
    uint32_t rank = 0;
    for(uint8_t i = 0; i < p; i++) {
        rank += pattern_engine_binom(v, i);
    }
    // colex rank within the popcount-p level
    uint8_t taken = 0;
    for(uint8_t bit = 0; bit < v; bit++) {
        if((combo >> bit) & 1u) {
            taken++;
            rank += pattern_engine_binom(bit, taken);
        }
    }
    return rank;
}

// Inverse of pattern_engine_hamming_rank: the rank-th combination over v slots.
static uint32_t pattern_engine_hamming_unrank(uint32_t rank, uint8_t v) {
    // find the popcount level
    uint8_t p = 0;
    for(;;) {
        uint32_t level = pattern_engine_binom(v, p);
        if(rank < level || p > v) break;
        rank -= level;
        p++;
    }
    if(p > v) p = v;
    // unrank within level p via greedy combinadic (highest slot first)
    uint32_t combo = 0;
    uint8_t remaining = p;
    for(int bit = (int)v - 1; bit >= 0 && remaining > 0; bit--) {
        uint32_t c = pattern_engine_binom((uint32_t)bit, remaining);
        if(rank >= c) {
            rank -= c;
            combo |= (1u << bit);
            remaining--;
        }
    }
    return combo;
}

// Build the list of varying bit positions for a bitmask pattern.
static uint8_t pattern_engine_varying_bits(uint32_t bitmask, uint8_t* bits_out) {
    uint8_t v = 0;
    for(uint8_t bit = 0; bit < 32; bit++) {
        if((bitmask >> bit) & 1u) {
            bits_out[v++] = bit;
        }
    }
    return v;
}

// Sample combination index (over the varying slots) for a bitmask pattern.
static uint32_t pattern_engine_sample_combo(uint32_t sample, const uint8_t* bits, uint8_t v) {
    uint32_t combo = 0;
    for(uint8_t s = 0; s < v; s++) {
        if((sample >> bits[s]) & 1u) {
            combo |= (1u << s);
        }
    }
    return combo;
}

uint32_t pattern_engine_uid_at(const PatternResult* result, uint32_t index) {
    if(!result) {
        return 0;
    }

    if(result->type == PatternBitmask) {
        uint8_t bits[32];
        uint8_t v = pattern_engine_varying_bits(result->bitmask, bits);

        // Gather distinct sample ranks (ascending).
        uint32_t sample_ranks[PATTERN_ENGINE_MAX_SAMPLES];
        uint8_t sr = 0;
        for(uint8_t i = 0; i < result->sample_count; i++) {
            uint32_t combo = pattern_engine_sample_combo(result->samples[i], bits, v);
            uint32_t r = pattern_engine_hamming_rank(combo, v);
            bool dup = false;
            for(uint8_t j = 0; j < sr; j++) {
                if(sample_ranks[j] == r) {
                    dup = true;
                    break;
                }
            }
            if(dup) continue;
            uint8_t k = sr;
            while(k > 0 && sample_ranks[k - 1] > r) {
                sample_ranks[k] = sample_ranks[k - 1];
                k--;
            }
            sample_ranks[k] = r;
            sr++;
        }

        uint64_t full = (v >= 31u) ? 0xFFFFFFFFULL : (uint64_t)(1u << v);
        bool omit = (result->sample_count > 0u) && ((full - (uint64_t)sr) > 0u);

        uint32_t rank = index;
        if(omit) {
            for(uint8_t i = 0; i < sr; i++) {
                if(sample_ranks[i] <= rank) rank++;
            }
        }
        uint32_t combo = pattern_engine_hamming_unrank(rank, v);
        uint32_t uid = result->start_uid;
        for(uint8_t s = 0; s < v; s++) {
            if((combo >> s) & 1u) {
                uid |= (1u << bits[s]);
            }
        }
        return uid;
    }

    // Linear family
    uint32_t step = (result->step == 0) ? 1u : result->step;
    uint32_t n = pattern_engine_linear_n(result);

    uint32_t sp[PATTERN_ENGINE_MAX_SAMPLES];
    uint8_t m = pattern_engine_linear_sample_positions(result, n, sp);
    bool omit = (m > 0u) && ((n - m) > 0u);

    uint32_t pos;
    if(omit) {
        // Candidates are 0..(n-m-1); clamp so an out-of-range index cannot
        // underflow a position computation in pattern_engine_linear_order.
        if(index >= n - m) index = n - m - 1u;
        pos = pattern_engine_linear_order(index, n, sp, m);
    } else {
        pos = (index < n) ? index : (n - 1u);
    }
    uint32_t domain = result->start_uid + pos * step;
    return pattern_engine_domain_to_uid(result->type, domain);
}

// Candidate count (post sample-skipping) for a detected pattern.
static uint32_t pattern_engine_candidate_count(const PatternResult* result) {
    if(result->type == PatternBitmask) {
        uint8_t v = pattern_engine_popcount32(result->bitmask);
        uint64_t full = (v >= 31u) ? MAX_RANGE_SIZE : (uint64_t)(1u << v);
        // distinct samples that are valid combos of this mask/base
        uint8_t bits[32];
        pattern_engine_varying_bits(result->bitmask, bits);
        uint32_t combos[PATTERN_ENGINE_MAX_SAMPLES];
        uint8_t distinct = 0;
        for(uint8_t i = 0; i < result->sample_count; i++) {
            if((result->samples[i] & ~result->bitmask) != result->start_uid) continue;
            uint32_t c = pattern_engine_sample_combo(result->samples[i], bits, v);
            bool seen = false;
            for(uint8_t j = 0; j < distinct; j++) {
                if(combos[j] == c) {
                    seen = true;
                    break;
                }
            }
            if(!seen) combos[distinct++] = c;
        }
        uint64_t count = full;
        if(result->sample_count > 0u && full > (uint64_t)distinct) {
            count = full - (uint64_t)distinct;
        }
        if(count > MAX_RANGE_SIZE) count = MAX_RANGE_SIZE;
        if(count == 0u) count = (full > MAX_RANGE_SIZE) ? MAX_RANGE_SIZE : full;
        return (uint32_t)count;
    }

    uint32_t n = pattern_engine_linear_n(result);
    uint32_t sp[PATTERN_ENGINE_MAX_SAMPLES];
    uint8_t m = pattern_engine_linear_sample_positions(result, n, sp);
    if(m > 0u && (n - m) > 0u) {
        return n - m;
    }
    return n;
}

// Finalize a detected result: store sorted samples and the candidate count.
static bool pattern_engine_finalize(PatternResult* result, const uint32_t* sorted, uint8_t count) {
    result->sample_count = count;
    for(uint8_t i = 0; i < count && i < PATTERN_ENGINE_MAX_SAMPLES; i++) {
        result->samples[i] = sorted[i];
    }
    result->range_size = pattern_engine_candidate_count(result);
    return true;
}

// ---------------------------------------------------------------------------
// Detection
// ---------------------------------------------------------------------------

bool pattern_engine_detect_bitmask(const uint32_t* uids, uint8_t count, PatternResult* result) {
    uint32_t and_mask = 0xFFFFFFFFu;
    uint32_t or_mask = 0x00000000u;

    for(uint8_t i = 0; i < count; i++) {
        and_mask &= uids[i];
        or_mask |= uids[i];
    }

    uint32_t bitmask = and_mask ^ or_mask;

    if(bitmask != 0) {
        result->type = PatternBitmask;
        result->start_uid = and_mask;
        result->end_uid = or_mask;
        result->step = 1;
        result->bitmask = bitmask;
        return true;
    }

    return false;
}

bool pattern_engine_detect(const uint32_t* uids, uint8_t count, PatternResult* result) {
    furi_assert(uids);
    furi_assert(result);

    if(!uids || !result || count == 0 || count > 5) {
        FURI_LOG_E(TAG, "Invalid UID count: %d", count);
        return false;
    }

    memset(result, 0, sizeof(*result));

    if(count == 1) {
        // Single card - use conservative range expansion
        result->type = PatternUnknown;
        result->start_uid = (uids[0] > 100u) ? uids[0] - 100u : 0u;
        result->end_uid = (uids[0] < 0xFFFFFF9Bu) ? uids[0] + 100u : 0xFFFFFFFFu;
        result->step = 1;
        if((uint64_t)result->end_uid - (uint64_t)result->start_uid + 1u > MAX_RANGE_SIZE) {
            result->end_uid = result->start_uid + MAX_RANGE_SIZE - 1u;
        }
        return pattern_engine_finalize(result, uids, count);
    }

    // Sort a local copy so card load order does not break delta-based detectors.
    uint32_t sorted[5];
    memcpy(sorted, uids, count * sizeof(uint32_t));
    pattern_engine_sort_uids(sorted, count);

    // Non-negative deltas between consecutive sorted UIDs (avoids int32 overflow).
    uint32_t deltas[4];
    for(uint8_t i = 0; i < count - 1; i++) {
        deltas[i] = sorted[i + 1] - sorted[i];
    }

    // Check for +1 linear pattern
    bool is_inc1 = true;
    for(uint8_t i = 0; i < count - 1; i++) {
        if(deltas[i] != 1u) {
            is_inc1 = false;
            break;
        }
    }

    if(is_inc1) {
        result->type = PatternInc1;
        result->start_uid = (sorted[0] > 100u) ? sorted[0] - 100u : 0u;
        result->end_uid = (sorted[count - 1] < 0xFFFFFF9Bu) ? sorted[count - 1] + 100u :
                                                              0xFFFFFFFFu;
        result->step = 1;
        if((uint64_t)result->end_uid - (uint64_t)result->start_uid + 1u > MAX_RANGE_SIZE) {
            result->end_uid = result->start_uid + MAX_RANGE_SIZE - 1u;
        }
        return pattern_engine_finalize(result, sorted, count);
    }

    // Check for 16-bit counter pattern (must run before generic +K, which would
    // otherwise swallow uniform 0x10000 steps)
    bool is_le16 = true;
    for(uint8_t i = 0; i < count - 1; i++) {
        if(deltas[i] != 0x10000u) {
            is_le16 = false;
            break;
        }
    }

    if(is_le16) {
        result->type = PatternLe16;
        uint32_t fixed_low = sorted[0] & 0x0000FFFFu;
        uint32_t first_high = (sorted[0] >> 16) & 0xFFFFu;
        uint32_t last_high = (sorted[count - 1] >> 16) & 0xFFFFu;

        uint32_t start_high = (first_high > 500u) ? first_high - 500u : 0u;
        uint32_t end_high = (last_high < 65035u) ? last_high + 500u : 0xFFFFu;

        if((end_high - start_high + 1u) > MAX_RANGE_SIZE) {
            end_high = start_high + MAX_RANGE_SIZE - 1u;
        }

        result->start_uid = (start_high << 16) | fixed_low;
        result->end_uid = (end_high << 16) | fixed_low;
        result->step = 0x10000u;
        return pattern_engine_finalize(result, sorted, count);
    }

    // Detector ordering note: every *uniform* detector (exact, unambiguous
    // stride) runs before the non-uniform +K GCD fallback below. Otherwise the
    // GCD grid can collapse a genuine LE/BCD counter onto a power-of-two stride
    // and steal it (e.g. LE 254,255,256 or BCD +2 across a decade boundary).

    // Uniform +K linear pattern (requires count >= 3 so 2-sample sets prefer the
    // bounded bitmask branch). A uniform raw stride above MAX_INCK_STEP (e.g. an
    // LE +1 counter's 0x01000000) is intentionally left for PatternLeInc below.
    if(count >= 3) {
        uint32_t uniform_k = deltas[0];
        bool is_uniform = (uniform_k > 1u);
        for(uint8_t i = 0; i < count - 1; i++) {
            if(deltas[i] != uniform_k) {
                is_uniform = false;
                break;
            }
        }

        if(is_uniform && uniform_k <= MAX_INCK_STEP) {
            uint32_t k = uniform_k;
            result->type = PatternIncK;
            // Expand by up to 5 steps in each direction while preserving the
            // exact modular residue class (start_uid % k == sorted[0] % k).
            uint32_t steps_back = sorted[0] / k;
            if(steps_back > 5u) steps_back = 5u;
            result->start_uid = sorted[0] - steps_back * k;

            uint32_t steps_fwd = (0xFFFFFFFFu - sorted[count - 1]) / k;
            if(steps_fwd > 5u) steps_fwd = 5u;
            result->end_uid = sorted[count - 1] + steps_fwd * k;
            result->step = k;
            result->end_uid =
                pattern_engine_cap_end(result->start_uid, result->end_uid, k, 0xFFFFFFFFu);
            return pattern_engine_finalize(result, sorted, count);
        }
    }

    // Byte-swapped (true little-endian) counter. A 4-byte UID that counts
    // little-endian (01 00 00 00, 02 00 00 00, ...) is read big-endian as
    // 0x01000000, 0x02000000, so its raw delta (0x01000000) blows past
    // MAX_INCK_STEP and is missed above. Byte-swapping exposes the real stride.
    if(count >= 3) {
        uint32_t swapped[5];
        for(uint8_t i = 0; i < count; i++) {
            swapped[i] = pattern_engine_bswap32(sorted[i]);
        }
        pattern_engine_sort_uids(swapped, count);

        uint32_t d = swapped[1] - swapped[0];
        bool uniform = (d >= 1u);
        for(uint8_t i = 0; i < count - 1; i++) {
            if(swapped[i + 1] - swapped[i] != d) {
                uniform = false;
                break;
            }
        }

        if(uniform && d >= 1u && d <= MAX_INCK_STEP) {
            result->type = PatternLeInc;
            // A +1 counter deserves the same wide window as PatternInc1 (+-100);
            // larger strides stay at +-5 steps like PatternIncK.
            uint32_t radius = (d == 1u) ? 100u : 5u;
            uint32_t steps_back = swapped[0] / d;
            if(steps_back > radius) steps_back = radius;
            result->start_uid = swapped[0] - steps_back * d; // domain = byte-swapped value

            uint32_t steps_fwd = (0xFFFFFFFFu - swapped[count - 1]) / d;
            if(steps_fwd > radius) steps_fwd = radius;
            result->end_uid = swapped[count - 1] + steps_fwd * d;
            result->step = d;
            result->end_uid =
                pattern_engine_cap_end(result->start_uid, result->end_uid, d, 0xFFFFFFFFu);
            return pattern_engine_finalize(result, sorted, count);
        }
    }

    // BCD (binary-coded decimal) counter. If every nibble of every sample is
    // 0..9 and the decimal values increment by a uniform step, count in decimal:
    // a 0x..59 -> 0x..60 transition is +1 decimal, not +7 hex, and the
    // enumeration skips all invalid A..F nibble combinations for free.
    if(count >= 3) {
        bool all_bcd = true;
        for(uint8_t i = 0; i < count; i++) {
            if(!pattern_engine_is_bcd(sorted[i])) {
                all_bcd = false;
                break;
            }
        }

        if(all_bcd) {
            uint32_t dec[5];
            for(uint8_t i = 0; i < count; i++) {
                dec[i] = pattern_engine_bcd_decode(sorted[i]);
            }
            // sorted raw order equals decimal order for valid BCD
            uint32_t d = dec[1] - dec[0];
            bool uniform = (d >= 1u);
            for(uint8_t i = 0; i < count - 1; i++) {
                if(dec[i + 1] - dec[i] != d) {
                    uniform = false;
                    break;
                }
            }

            if(uniform && d >= 1u && d <= MAX_INCK_STEP) {
                result->type = PatternBcd;
                uint32_t radius = (d == 1u) ? 100u : 5u;
                uint32_t steps_back = dec[0] / d;
                if(steps_back > radius) steps_back = radius;
                result->start_uid = dec[0] - steps_back * d; // domain = decimal value

                uint32_t steps_fwd = (BCD_MAX_DECIMAL - dec[count - 1]) / d;
                if(steps_fwd > radius) steps_fwd = radius;
                result->end_uid = dec[count - 1] + steps_fwd * d;
                result->step = d;
                result->end_uid =
                    pattern_engine_cap_end(result->start_uid, result->end_uid, d, BCD_MAX_DECIMAL);
                return pattern_engine_finalize(result, sorted, count);
            }
        }
    }

    // Non-uniform +K fallback: mixed power-of-two strides collapse onto their
    // GCD grid. Runs last so it cannot pre-empt a genuine uniform LE/BCD counter.
    if(count >= 3) {
        uint32_t g = 0;
        bool all_positive = true;
        for(uint8_t i = 0; i < count - 1; i++) {
            if(deltas[i] == 0) {
                all_positive = false;
                break;
            }
            g = pattern_engine_gcd(g, deltas[i]);
        }
        if(all_positive && g > 1u && (g & (g - 1u)) == 0 && g <= MAX_INCK_STEP) {
            uint32_t k = g;
            result->type = PatternIncK;
            uint32_t steps_back = sorted[0] / k;
            if(steps_back > 5u) steps_back = 5u;
            result->start_uid = sorted[0] - steps_back * k;

            uint32_t steps_fwd = (0xFFFFFFFFu - sorted[count - 1]) / k;
            if(steps_fwd > 5u) steps_fwd = 5u;
            result->end_uid = sorted[count - 1] + steps_fwd * k;
            result->step = k;
            result->end_uid =
                pattern_engine_cap_end(result->start_uid, result->end_uid, k, 0xFFFFFFFFu);
            return pattern_engine_finalize(result, sorted, count);
        }
    }

    if(pattern_engine_detect_bitmask(sorted, count, result)) {
        return pattern_engine_finalize(result, sorted, count);
    }

    // Unknown pattern (e.g., all samples identical) - expand around min/max
    result->type = PatternUnknown;

    uint32_t min_uid = sorted[0];
    uint32_t max_uid = sorted[count - 1];
    uint32_t gap = max_uid - min_uid;

    uint32_t expansion = 100u;
    if(gap > 1000u) {
        expansion = 50u;
    } else if(gap > 100u) {
        expansion = 75u;
    }

    result->start_uid = (min_uid > expansion) ? min_uid - expansion : 0u;
    result->end_uid = (max_uid < (0xFFFFFFFFu - expansion)) ? max_uid + expansion : 0xFFFFFFFFu;
    result->step = 1;
    if((uint64_t)result->end_uid - (uint64_t)result->start_uid + 1u > MAX_RANGE_SIZE) {
        result->end_uid = result->start_uid + MAX_RANGE_SIZE - 1u;
    }

    return pattern_engine_finalize(result, sorted, count);
}

// ---------------------------------------------------------------------------
// Range building (test/consumer helper; the live loop uses uid_at directly)
// ---------------------------------------------------------------------------

bool pattern_engine_build_range(
    const PatternResult* result,
    uint32_t* range,
    uint16_t range_size,
    uint16_t* actual_size) {
    if(!result || !range || !actual_size) {
        FURI_LOG_E(TAG, "[BUILD_RANGE] NULL pointer passed");
        return false;
    }

    if(range_size == 0 || range_size > MAX_RANGE_SIZE) {
        FURI_LOG_E(
            TAG, "[BUILD_RANGE] Invalid range_size: %d (max: %u)", range_size, MAX_RANGE_SIZE);
        return false;
    }

    FURI_LOG_D(
        TAG,
        "[BUILD_RANGE] Starting build: start=%08lX, end=%08lX, step=%lu, range_size=%lu",
        result->start_uid,
        result->end_uid,
        result->step,
        result->range_size);

    if(result->start_uid > result->end_uid) {
        FURI_LOG_E(TAG, "Invalid range: start=%lu > end=%lu", result->start_uid, result->end_uid);
        return false;
    }

    if(result->step == 0) {
        FURI_LOG_E(TAG, "Invalid step: %lu", result->step);
        return false;
    }

    if(result->type == PatternBitmask) {
        if(result->range_size > MAX_RANGE_SIZE) {
            FURI_LOG_E(
                TAG,
                "[BUILD_RANGE] Bitmask range too large: %lu > %u",
                result->range_size,
                MAX_RANGE_SIZE);
            return false;
        }
    } else if(!pattern_engine_validate_range(result->start_uid, result->end_uid, result->step)) {
        FURI_LOG_E(
            TAG,
            "Invalid range: start=%lu, end=%lu, step=%lu",
            result->start_uid,
            result->end_uid,
            result->step);
        return false;
    }

    uint32_t limit = result->range_size;
    if(limit > range_size) limit = range_size;
    if(limit > MAX_RANGE_SIZE) limit = MAX_RANGE_SIZE;

    for(uint32_t i = 0; i < limit; i++) {
        range[i] = pattern_engine_uid_at(result, i);
    }
    *actual_size = (uint16_t)limit;

    FURI_LOG_I(TAG, "[BUILD_RANGE] Completed: built range with %d UIDs", *actual_size);
    return true;
}

const char* pattern_engine_get_name(PatternType type) {
    switch(type) {
    case PatternInc1:
        return "+1 Linear";
    case PatternIncK:
        return "+K Linear";
    case PatternLe16:
        // Historical name; detects a counter in the upper 16 bits (lower 16 fixed).
        return "16-bit LE Counter";
    case PatternLeInc:
        return "LE Counter";
    case PatternBcd:
        return "BCD Counter";
    case PatternBitmask:
        return "Bitmask";
    case PatternUnknown:
    default:
        return "Unknown (±256)";
    }
}

bool pattern_engine_validate_range(uint32_t start, uint32_t end, uint32_t step) {
    if(step == 0) {
        FURI_LOG_E(TAG, "[VALIDATE_RANGE] Invalid step: 0");
        return false;
    }

    if(start >= end) {
        FURI_LOG_E(TAG, "[VALIDATE_RANGE] Invalid range: start >= end");
        return false;
    }

    uint64_t range_size = ((uint64_t)end - (uint64_t)start) / (uint64_t)step + 1u;
    if(range_size > MAX_RANGE_SIZE) {
        FURI_LOG_E(TAG, "[VALIDATE_RANGE] Range too large: %llu > %u", range_size, MAX_RANGE_SIZE);
        return false;
    }

    return true;
}
