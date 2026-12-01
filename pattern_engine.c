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
#define FURI_LOG_E(tag, ...) (void)(tag)
#define FURI_LOG_W(tag, ...) (void)(tag)
#define FURI_LOG_D(tag, ...) (void)(tag)
#define FURI_LOG_I(tag, ...) (void)(tag)
#define furi_assert(condition) (void)(condition)
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif

#include <string.h>

#define TAG "PatternEngine"
#define MAX_RANGE_SIZE 1000u
#define DEFAULT_RANGE_EXPANSION 256u
// Largest step the +K detector will accept; beyond this a step is almost
// certainly noise and the search should fall through to bitmask/unknown.
#define MAX_INCK_STEP 0x100000u

static uint32_t pattern_engine_gcd(uint32_t a, uint32_t b) {
    while(b != 0) {
        uint32_t t = a % b;
        a = b;
        b = t;
    }
    return a;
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

        uint8_t popcount = 0;
        for(uint8_t i = 0; i < 32; i++) {
            if((bitmask >> i) & 1u) {
                popcount++;
            }
        }
        result->range_size = (popcount >= 10) ? MAX_RANGE_SIZE : (1u << popcount);
        if(result->range_size > MAX_RANGE_SIZE) {
            result->range_size = MAX_RANGE_SIZE;
        }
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
        uint64_t size64 = (uint64_t)result->end_uid - (uint64_t)result->start_uid + 1u;
        if(size64 > MAX_RANGE_SIZE) {
            size64 = MAX_RANGE_SIZE;
            result->end_uid = result->start_uid + MAX_RANGE_SIZE - 1u;
        }
        result->range_size = (uint32_t)size64;
        return true;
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
        result->end_uid = (sorted[count - 1] < 0xFFFFFF9Bu) ? sorted[count - 1] + 100u : 0xFFFFFFFFu;
        result->step = 1;
        uint64_t size64 = (uint64_t)result->end_uid - (uint64_t)result->start_uid + 1u;
        if(size64 > MAX_RANGE_SIZE) {
            size64 = MAX_RANGE_SIZE;
            result->end_uid = result->start_uid + MAX_RANGE_SIZE - 1u;
        }
        result->range_size = (uint32_t)size64;
        return true;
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
        result->range_size = (end_high - start_high) + 1u;
        return true;
    }

    // Check for +k linear pattern (requires count >= 3 so 2-sample sets prefer
    // the bounded bitmask branch).
    if(count >= 3) {
        uint32_t uniform_k = deltas[0];
        bool is_uniform = (uniform_k > 1u);
        for(uint8_t i = 0; i < count - 1; i++) {
            if(deltas[i] != uniform_k) {
                is_uniform = false;
                break;
            }
        }

        uint32_t k = 0;
        if(is_uniform) {
            k = uniform_k;
        } else {
            uint32_t g = 0;
            bool all_positive = true;
            for(uint8_t i = 0; i < count - 1; i++) {
                if(deltas[i] == 0) {
                    all_positive = false;
                    break;
                }
                g = pattern_engine_gcd(g, deltas[i]);
            }
            if(all_positive && g > 1u && (g & (g - 1u)) == 0) {
                k = g;
            }
        }

        if(k > 1u && k <= MAX_INCK_STEP) {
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
            uint64_t size64 =
                ((uint64_t)result->end_uid - (uint64_t)result->start_uid) / (uint64_t)k + 1u;
            if(size64 > MAX_RANGE_SIZE) {
                size64 = MAX_RANGE_SIZE;
                uint64_t capped_end =
                    (uint64_t)result->start_uid + (uint64_t)(MAX_RANGE_SIZE - 1u) * (uint64_t)k;
                if(capped_end > 0xFFFFFFFFULL) {
                    size64 = (0xFFFFFFFFULL - (uint64_t)result->start_uid) / (uint64_t)k + 1u;
                    capped_end = (uint64_t)result->start_uid + (size64 - 1u) * (uint64_t)k;
                }
                result->end_uid = (uint32_t)capped_end;
            }
            result->range_size = (uint32_t)size64;
            return true;
        }
    }

    if(pattern_engine_detect_bitmask(sorted, count, result)) {
        return true;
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
    result->end_uid =
        (max_uid < (0xFFFFFFFFu - expansion)) ? max_uid + expansion : 0xFFFFFFFFu;
    result->step = 1;
    uint64_t size64 = (uint64_t)result->end_uid - (uint64_t)result->start_uid + 1u;
    if(size64 > MAX_RANGE_SIZE) {
        size64 = MAX_RANGE_SIZE;
        result->end_uid = result->start_uid + MAX_RANGE_SIZE - 1u;
    }
    result->range_size = (uint32_t)size64;

    return true;
}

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

    *actual_size = 0;

    if(result->type == PatternBitmask) {
        uint32_t base = result->start_uid;
        uint32_t bitmask = result->bitmask;
        uint32_t i = 0;

        while(i < result->range_size && *actual_size < range_size) {
            uint32_t current_uid = base;
            uint32_t temp = i;
            for(uint8_t j = 0; j < 32; j++) {
                if((bitmask >> j) & 1u) {
                    if(temp & 1u) {
                        current_uid |= (1u << j);
                    }
                    temp >>= 1;
                }
            }
            range[*actual_size] = current_uid;
            (*actual_size)++;
            i++;
        }
    } else {
        uint32_t current = result->start_uid;
        uint16_t max_iterations = (uint16_t)MIN((uint32_t)range_size, result->range_size);

        while(current <= result->end_uid && *actual_size < max_iterations) {
            if(*actual_size >= range_size) {
                break;
            }

            range[*actual_size] = current;
            (*actual_size)++;

            if(current > (UINT32_MAX - result->step)) {
                break;
            }

            current += result->step;

            if(*actual_size >= MAX_RANGE_SIZE) {
                break;
            }
        }
    }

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
        return "16-bit LE Counter";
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
        FURI_LOG_E(
            TAG, "[VALIDATE_RANGE] Range too large: %llu > %u", range_size, MAX_RANGE_SIZE);
        return false;
    }

    return true;
}
