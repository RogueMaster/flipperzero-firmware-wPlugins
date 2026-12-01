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

#ifndef UID_BRUTE_SMART_PATTERN_ENGINE_H
#define UID_BRUTE_SMART_PATTERN_ENGINE_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PATTERN_ENGINE_MAX_SAMPLES 5u

typedef enum {
    PatternUnknown,
    PatternInc1,
    PatternIncK,
    PatternLe16,
    PatternBitmask,
    PatternLeInc, // byte-swapped (little-endian) counter: raw UID = bswap32(domain)
    PatternBcd    // binary-coded-decimal counter: raw UID = bcd_encode(decimal domain)
} PatternType;

/**
 * Pattern description plus the observed samples that produced it.
 *
 * start_uid/end_uid/step live in the pattern's native *domain*:
 *   - Inc1 / IncK / Unknown / Bitmask : raw 32-bit UID values
 *   - PatternLeInc                     : the byte-swapped counter value
 *                                        (emitted UID = bswap32(domain value))
 *   - PatternBcd                       : the decimal counter value
 *                                        (emitted UID = packed BCD of the value)
 *
 * range_size is the number of *candidate* UIDs pattern_engine_uid_at() yields:
 * the full ordered enumeration with the known samples removed (see uid_at).
 *
 * samples[] holds the observed UIDs sorted ascending; sample_count == 0 means
 * "no samples recorded" and disables reordering/sample-skipping (plain ascending
 * enumeration), which keeps manually constructed PatternResults deterministic.
 */
typedef struct {
    PatternType type;
    uint32_t start_uid;
    uint32_t end_uid;
    uint32_t step;
    uint32_t range_size;
    uint32_t bitmask;
    uint32_t samples[PATTERN_ENGINE_MAX_SAMPLES];
    uint8_t sample_count;
} PatternResult;

/**
 * @brief Detect pattern from array of UIDs
 * @param uids Array of UIDs
 * @param count Number of UIDs in array
 * @param result Pointer to store pattern detection result
 * @return true if pattern detected, false otherwise
 */
bool pattern_engine_detect(const uint32_t* uids, uint8_t count, PatternResult* result);

/**
 * @brief Build range of UIDs based on pattern
 * @param result Pattern result containing range information
 * @param range Buffer to store generated UIDs
 * @param range_size Size of range buffer
 * @param actual_size Pointer to store actual number of UIDs generated
 * @return true if range built successfully, false otherwise
 */
bool pattern_engine_build_range(
    const PatternResult* result,
    uint32_t* range,
    uint16_t range_size,
    uint16_t* actual_size);

/**
 * @brief Return the index-th candidate UID of a detected pattern.
 *
 * This is the single source of truth for candidate ordering, shared by the
 * live brute-force loop and pattern_engine_build_range(). The sequence:
 *   - skips the known samples (result->samples), so already-owned cards are
 *     never emulated (unless skipping would leave nothing, then they are kept);
 *   - for linear patterns, walks the gaps between the samples first, then
 *     alternates outward (min-1, max+1, min-2, max+2, ...), because an unknown
 *     card from the same batch sits statistically close to the known ones;
 *   - for bitmask patterns, enumerates by ascending Hamming distance so low
 *     bit-flip combinations are tried before deep ones.
 *
 * @param result Detected pattern (with samples populated by pattern_engine_detect)
 * @param index  Candidate index in [0, result->range_size)
 * @return The candidate UID, or result->start_uid on invalid input
 */
uint32_t pattern_engine_uid_at(const PatternResult* result, uint32_t index);

/**
 * @brief Get human-readable pattern name
 * @param type Pattern type
 * @return String representation of pattern type
 */
const char* pattern_engine_get_name(PatternType type);

/**
 * @brief Validate UID range
 * @param start Starting UID
 * @param end Ending UID
 * @param step Step size
 * @return true if range is valid, false otherwise
 */
bool pattern_engine_validate_range(uint32_t start, uint32_t end, uint32_t step);

/**
 * @brief Extract variable 32-bit UID (and optional 3-byte prefix for 7-byte UIDs)
 * @param raw_uid Raw UID bytes from ISO14443-3A tag
 * @param uid_len UID length (must be 4 or 7)
 * @param uid_out Output 32-bit big-endian UID value (low 4 bytes for 7-byte UIDs)
 * @param prefix_out Optional 3-byte output buffer for 7-byte UID manufacturer prefix
 * @return true if valid 4- or 7-byte non-degenerate UID extracted, false otherwise
 */
bool pattern_engine_extract_uid(
    const uint8_t* raw_uid,
    uint8_t uid_len,
    uint32_t* uid_out,
    uint8_t prefix_out[3]);

#ifdef __cplusplus
}
#endif

#endif // UID_BRUTE_SMART_PATTERN_ENGINE_H