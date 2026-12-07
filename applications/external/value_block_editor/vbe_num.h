#pragma once

/** Pure arithmetic for advanced fields (1/2/3/4/8 bytes, LE/BE, signed/unsigned) on 16-byte
 *  blocks. No firmware dependencies, so it is tested on the host (test/test_vbe_num.c). */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint8_t sector, block, offset, length; // length in {1,2,3,4,8}; block in 0..2
    bool little_endian, is_signed;
} VbeField;

/** Sign and magnitude, so the whole i64 and u64 ranges fit. Zero is never negative. */
typedef struct {
    bool neg;
    uint64_t mag;
} VbeNum;

typedef enum {
    VbeStepChanged,
    VbeStepAtMin,
    VbeStepAtMax,
    VbeStepNotValue,
} VbeStepResult;

/** sector <= 15, block <= 2 (never the trailer), length in {1,2,3,4,8}, offset + length <= 16. */
bool vbe_field_is_valid(const VbeField* f);

VbeNum vbe_field_decode(const uint8_t block[16], const VbeField* f);

/** False (block untouched) if `v` is outside the range of the type. */
bool vbe_field_encode(uint8_t block[16], const VbeField* f, VbeNum v);

void vbe_field_range(const VbeField* f, VbeNum* min, VbeNum* max);

/** cur +/- step, clamped to [min, max]. `out` is always filled. */
VbeStepResult
    vbe_num_step(VbeNum cur, bool up, uint32_t step, VbeNum min, VbeNum max, VbeNum* out);

void vbe_num_to_str(VbeNum v, char* out, size_t out_size);
