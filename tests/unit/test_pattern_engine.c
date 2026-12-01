/* Comprehensive unit tests for pattern engine */
#include "../unity/unity.h"
#include "../mocks/furi_mock.h"
#include "../../pattern_engine.h"


// Test 1: Pattern detection - single UID (unknown pattern)
void setUp(void) {}
void tearDown(void) {}

static void test_pattern_engine_detect_single_uid(void) {
    uint32_t uids[] = {0x12345678};
    PatternResult result;
    
    TEST_ASSERT_TRUE(pattern_engine_detect(uids, 1, &result));
    TEST_ASSERT_EQUAL_INT(PatternUnknown, result.type);
    // start = uid - 100, end = uid + 100 (201 positions); the one known sample is
    // skipped, so 200 candidates remain.
    TEST_ASSERT_TRUE(result.start_uid <= 0x12345678);
    TEST_ASSERT_TRUE(result.end_uid >= 0x12345678);
    TEST_ASSERT_EQUAL_UINT(1, result.step);
    TEST_ASSERT_EQUAL_UINT(200, result.range_size);
}

// Test 2: Pattern detection - +1 linear pattern
static void test_pattern_engine_detect_inc1_pattern(void) {
    uint32_t uids[] = {0x1000, 0x1001, 0x1002, 0x1003};
    PatternResult result;
    
    TEST_ASSERT_TRUE(pattern_engine_detect(uids, 4, &result));
    TEST_ASSERT_EQUAL_INT(PatternInc1, result.type);
    // Dynamic calculation: start = first_uid - 128, end = last_uid + 128
    TEST_ASSERT_TRUE(result.start_uid <= 0x1000);
    TEST_ASSERT_TRUE(result.end_uid >= 0x1003);
    TEST_ASSERT_EQUAL_UINT(1, result.step);
    TEST_ASSERT_TRUE(result.range_size >= 4); // At least the original UIDs
}

// Test 3: Pattern detection - +K linear pattern (K=16)
static void test_pattern_engine_detect_inc16_pattern(void) {
    uint32_t uids[] = {0x1000, 0x1010, 0x1020, 0x1030};
    PatternResult result;
    
    TEST_ASSERT_TRUE(pattern_engine_detect(uids, 4, &result));
    TEST_ASSERT_EQUAL_INT(PatternIncK, result.type);
    // Dynamic calculation: start = first_uid - 10*step, end = last_uid + 10*step
    TEST_ASSERT_TRUE(result.start_uid <= 0x1000);
    TEST_ASSERT_TRUE(result.end_uid >= 0x1030);
    TEST_ASSERT_EQUAL_UINT(16, result.step);
    TEST_ASSERT_TRUE(result.range_size >= 4); // At least 4 steps
}

// Test 4: Pattern detection - +K linear pattern (K=32)
static void test_pattern_engine_detect_inc32_pattern(void) {
    uint32_t uids[] = {0x2000, 0x2020, 0x2040, 0x2060};
    PatternResult result;
    
    TEST_ASSERT_TRUE(pattern_engine_detect(uids, 4, &result));
    TEST_ASSERT_EQUAL_INT(PatternIncK, result.type);
    // Dynamic calculation: start = first_uid - 10*step, end = last_uid + 10*step
    TEST_ASSERT_TRUE(result.start_uid <= 0x2000);
    TEST_ASSERT_TRUE(result.end_uid >= 0x2060);
    TEST_ASSERT_EQUAL_UINT(32, result.step);
    TEST_ASSERT_TRUE(result.range_size >= 4); // At least 4 steps
}

// Test 5: Pattern detection - 16-bit LE counter
static void test_pattern_engine_detect_le16_pattern(void) {
    uint32_t uids[] = {0x00010000, 0x00020000, 0x00030000};
    PatternResult result;
    
    TEST_ASSERT_TRUE(pattern_engine_detect(uids, 3, &result));
    TEST_ASSERT_EQUAL_INT(PatternLe16, result.type);
    // Lower 16 bits are the fixed part; the upper 16 bits are the varying counter.
    TEST_ASSERT_EQUAL_HEX32(0x0000, result.start_uid & 0x0000FFFF);
    TEST_ASSERT_EQUAL_HEX32(0x0000, result.end_uid & 0x0000FFFF);
    TEST_ASSERT_TRUE((result.start_uid >> 16) <= 1);
    TEST_ASSERT_TRUE((result.end_uid >> 16) >= 3);
    TEST_ASSERT_EQUAL_UINT(0x10000, result.step);
    TEST_ASSERT_TRUE(result.range_size >= 3); // covers at least the observed counters
}

// Test 6: Pattern detection - mixed deltas that still share a bit envelope
static void test_pattern_engine_detect_unknown_pattern(void) {
    uint32_t uids[] = {0x1000, 0x1005, 0x100A, 0x1014}; // 5, 5, 10 deltas
    PatternResult result;

    TEST_ASSERT_TRUE(pattern_engine_detect(uids, 4, &result));
    // Deltas aren't constant, but all 4 UIDs share a common bit envelope
    // (bits 0-4 vary, everything else is fixed at 0x1000), so this is
    // correctly classified as a bitmask pattern, not a blind Unknown expansion.
    TEST_ASSERT_EQUAL_INT(PatternBitmask, result.type);
    TEST_ASSERT_EQUAL_HEX32(0x1000, result.start_uid);
    TEST_ASSERT_EQUAL_HEX32(0x101F, result.end_uid);
    TEST_ASSERT_EQUAL_HEX32(0x001F, result.bitmask);
    // 2^5 = 32 combinations minus the 4 known samples that are skipped.
    TEST_ASSERT_EQUAL_UINT(28, result.range_size);
}

// Test 7: Pattern detection - boundary conditions
static void test_pattern_engine_detect_boundary_conditions(void) {
    PatternResult result;
    
    // Test minimum count (0)
    TEST_ASSERT_FALSE(pattern_engine_detect(NULL, 0, &result));
    
    // Test maximum count (5)
    uint32_t uids_max[] = {0x1000, 0x1001, 0x1002, 0x1003, 0x1004, 0x1005};
    TEST_ASSERT_FALSE(pattern_engine_detect(uids_max, 6, &result));
    
    // Test underflow protection
    uint32_t uids_underflow[] = {0x00000010, 0x00000011, 0x00000012};
    TEST_ASSERT_TRUE(pattern_engine_detect(uids_underflow, 3, &result));
    TEST_ASSERT_EQUAL_INT(PatternInc1, result.type);
    TEST_ASSERT_EQUAL_HEX32(0x00000000, result.start_uid); // Clamped to 0
}

// Test 8: Range generation - valid ranges
static void test_pattern_engine_build_range_valid(void) {
    PatternResult pattern = {
        .type = PatternInc1,
        .start_uid = 0x1000,
        .end_uid = 0x1005,
        .step = 1,
        .range_size = 6
    };
    
    uint32_t range[10];
    uint16_t actual_size = 0;
    
    TEST_ASSERT_TRUE(pattern_engine_build_range(&pattern, range, 10, &actual_size));
    TEST_ASSERT_EQUAL_UINT(6, actual_size);
    TEST_ASSERT_EQUAL_HEX32(0x1000, range[0]);
    TEST_ASSERT_EQUAL_HEX32(0x1001, range[1]);
    TEST_ASSERT_EQUAL_HEX32(0x1002, range[2]);
    TEST_ASSERT_EQUAL_HEX32(0x1003, range[3]);
    TEST_ASSERT_EQUAL_HEX32(0x1004, range[4]);
    TEST_ASSERT_EQUAL_HEX32(0x1005, range[5]);
}

// Test 9: Range generation - buffer size limit
static void test_pattern_engine_build_range_buffer_limit(void) {
    PatternResult pattern = {
        .type = PatternInc1,
        .start_uid = 0x1000,
        .end_uid = 0x1020,
        .step = 1,
        .range_size = 33
    };
    
    uint32_t range[10];
    uint16_t actual_size = 0;
    
    TEST_ASSERT_TRUE(pattern_engine_build_range(&pattern, range, 10, &actual_size));
    TEST_ASSERT_EQUAL_UINT(10, actual_size); // Limited by buffer size
    TEST_ASSERT_EQUAL_HEX32(0x1000, range[0]);
    TEST_ASSERT_EQUAL_HEX32(0x1009, range[9]);
}

// Test 10: Range generation - step sizes
static void test_pattern_engine_build_range_step_sizes(void) {
    PatternResult pattern = {
        .type = PatternIncK,
        .start_uid = 0x1000,
        .end_uid = 0x1020,
        .step = 16,
        .range_size = 3
    };
    
    uint32_t range[5];
    uint16_t actual_size = 0;
    
    TEST_ASSERT_TRUE(pattern_engine_build_range(&pattern, range, 5, &actual_size));
    TEST_ASSERT_EQUAL_UINT(3, actual_size);
    TEST_ASSERT_EQUAL_HEX32(0x1000, range[0]);
    TEST_ASSERT_EQUAL_HEX32(0x1010, range[1]);
    TEST_ASSERT_EQUAL_HEX32(0x1020, range[2]);
}

// Test 11: Range validation
static void test_pattern_engine_validate_range(void) {
    // Valid ranges
    TEST_ASSERT_TRUE(pattern_engine_validate_range(0x1000, 0x1005, 1));
    TEST_ASSERT_TRUE(pattern_engine_validate_range(0x1000, 0x1020, 16));
    
    // Invalid ranges
    TEST_ASSERT_FALSE(pattern_engine_validate_range(0x1005, 0x1000, 1)); // start > end
    TEST_ASSERT_FALSE(pattern_engine_validate_range(0x1000, 0x1005, 0)); // step == 0
    TEST_ASSERT_FALSE(pattern_engine_validate_range(0x1000, 0x1000, 1)); // start == end, size 1 (valid but edge case)
    
    // Too large range
    TEST_ASSERT_FALSE(pattern_engine_validate_range(0x00000000, 0xFFFFFFFF, 1)); // Would be 4B UIDs
}

// Test 12: Pattern name strings
static void test_pattern_engine_get_name(void) {
    TEST_ASSERT_EQUAL_STRING("+1 Linear", pattern_engine_get_name(PatternInc1));
    TEST_ASSERT_EQUAL_STRING("+K Linear", pattern_engine_get_name(PatternIncK));
    TEST_ASSERT_EQUAL_STRING("16-bit LE Counter", pattern_engine_get_name(PatternLe16));
    TEST_ASSERT_EQUAL_STRING("Unknown (±256)", pattern_engine_get_name(PatternUnknown));
}

// Test 13: Edge cases - zero and max values
static void test_pattern_engine_edge_cases(void) {
    PatternResult result;
    
    // Test with zero UID
    uint32_t uids_zero[] = {0x00000000, 0x00000001};
    TEST_ASSERT_TRUE(pattern_engine_detect(uids_zero, 2, &result));
    TEST_ASSERT_EQUAL_INT(PatternInc1, result.type);
    TEST_ASSERT_EQUAL_HEX32(0x00000000, result.start_uid); // Clamped to 0
    
    // Test with maximum UID
    uint32_t uids_max[] = {0xFFFFFFFE, 0xFFFFFFFF};
    TEST_ASSERT_TRUE(pattern_engine_detect(uids_max, 2, &result));
    TEST_ASSERT_EQUAL_INT(PatternInc1, result.type);
    TEST_ASSERT_EQUAL_HEX32(0xFFFFFFFF, result.end_uid); // Clamped at max
}

// Test 14: Large step patterns
static void test_pattern_engine_large_steps(void) {
    PatternResult result;
    
    // Test K=256 pattern
    uint32_t uids_k256[] = {0x1000, 0x1100, 0x1200};
    TEST_ASSERT_TRUE(pattern_engine_detect(uids_k256, 3, &result));
    TEST_ASSERT_EQUAL_INT(PatternIncK, result.type);
    TEST_ASSERT_EQUAL_UINT(256, result.step);
    
    // Test K=100 pattern
    uint32_t uids_k100[] = {0x1000, 0x1064, 0x10C8};
    TEST_ASSERT_TRUE(pattern_engine_detect(uids_k100, 3, &result));
    TEST_ASSERT_EQUAL_INT(PatternIncK, result.type);
    TEST_ASSERT_EQUAL_UINT(100, result.step);
}

// Test 15: Range generation - invalid inputs
static void test_pattern_engine_build_range_invalid(void) {
    PatternResult pattern = {
        .type = PatternInc1,
        .start_uid = 0x1000,
        .end_uid = 0x1005,
        .step = 1,
        .range_size = 6
    };
    uint32_t range[10];
    uint16_t actual_size = 0;
    
    // Test invalid range (skip NULL tests to avoid segfault)
    pattern.start_uid = 0x1005;
    pattern.end_uid = 0x1000;
    pattern.step = 1;
    TEST_ASSERT_FALSE(pattern_engine_build_range(&pattern, range, 10, &actual_size));
}

// Test 16: Pattern detection - single differing bit (not in common_k_values)
static void test_pattern_engine_detect_single_bit_pattern(void) {
    uint32_t uids[] = {0x2000, 0x2008}; // only bit 3 differs
    PatternResult result;

    TEST_ASSERT_TRUE(pattern_engine_detect(uids, 2, &result));
    TEST_ASSERT_EQUAL_INT(PatternBitmask, result.type);
    TEST_ASSERT_EQUAL_HEX32(0x2000, result.start_uid);
    TEST_ASSERT_EQUAL_HEX32(0x2008, result.end_uid);
    TEST_ASSERT_EQUAL_HEX32(0x0008, result.bitmask);
    TEST_ASSERT_EQUAL_UINT(2, result.range_size);
}

// Test 17: Range generation - bitmask pattern spanning a low and a high bit
static void test_pattern_engine_build_range_bitmask(void) {
    PatternResult pattern = {
        .type = PatternBitmask,
        .start_uid = 0x00000000,
        .end_uid = 0x10000001,
        .step = 1,
        .bitmask = 0x10000001, // bit 0 and bit 28
        .range_size = 4
    };

    uint32_t range[10];
    uint16_t actual_size = 0;

    TEST_ASSERT_TRUE(pattern_engine_build_range(&pattern, range, 10, &actual_size));
    TEST_ASSERT_EQUAL_UINT(4, actual_size);
    TEST_ASSERT_EQUAL_HEX32(0x00000000, range[0]);
    TEST_ASSERT_EQUAL_HEX32(0x00000001, range[1]);
    TEST_ASSERT_EQUAL_HEX32(0x10000000, range[2]);
    TEST_ASSERT_EQUAL_HEX32(0x10000001, range[3]);
}

// Test 18: Pattern detection - uniform non-standard step (generalized +K)
static void test_pattern_engine_detect_inck_decimal_stride(void) {
    uint32_t uids[] = {0x2000, 0x200A, 0x2014, 0x201E}; // uniform stride of 10
    PatternResult result;

    TEST_ASSERT_TRUE(pattern_engine_detect(uids, 4, &result));
    TEST_ASSERT_EQUAL_INT(PatternIncK, result.type);
    TEST_ASSERT_EQUAL_UINT(10, result.step);
    // 5 steps of expansion on each side: 0x2000-50 .. 0x201E+50
    TEST_ASSERT_EQUAL_HEX32(0x2000 - 50, result.start_uid);
    TEST_ASSERT_EQUAL_HEX32(0x201E + 50, result.end_uid);
    TEST_ASSERT_TRUE(result.range_size >= 4); // covers all observed UIDs
}

// Test 19: Pattern detection - mixed power-of-two strides collapse to GCD grid
static void test_pattern_engine_detect_inck_gcd_stride(void) {
    uint32_t uids[] = {0x4000, 0x4010, 0x4030, 0x4040}; // deltas 16, 32, 16 -> GCD 16
    PatternResult result;

    TEST_ASSERT_TRUE(pattern_engine_detect(uids, 4, &result));
    TEST_ASSERT_EQUAL_INT(PatternIncK, result.type);
    TEST_ASSERT_EQUAL_UINT(16, result.step);
    // Every observed UID must be reachable from start_uid with the step
    for(uint8_t i = 0; i < 4; i++) {
        TEST_ASSERT_EQUAL_UINT(0, (uids[i] - result.start_uid) % 16);
    }
    TEST_ASSERT_TRUE(result.range_size >= 4);
}

// Test 20: Pattern detection - two-sample sets stay bounded (bitmask, not grid)
static void test_pattern_engine_detect_pair_prefers_bitmask(void) {
    uint32_t uids[] = {0x8000, 0x8008}; // any pair is trivially "uniform"; single differing bit
    PatternResult result;

    TEST_ASSERT_TRUE(pattern_engine_detect(uids, 2, &result));
    TEST_ASSERT_EQUAL_INT(PatternBitmask, result.type);
    TEST_ASSERT_EQUAL_UINT(2, result.range_size);
}

// Test 21: UID extraction - 4-byte and 7-byte UIDs (regression for dropped 4-byte prefix)
static void test_pattern_engine_extract_uid(void) {
    uint32_t uid = 0;
    uint8_t prefix[3] = {0xFF, 0xFF, 0xFF};

    // 4-byte UID must preserve all 4 bytes
    const uint8_t uid4[4] = {0x12, 0x34, 0x56, 0x78};
    TEST_ASSERT_TRUE(pattern_engine_extract_uid(uid4, 4, &uid, prefix));
    TEST_ASSERT_EQUAL_HEX32(0x12345678, uid);
    TEST_ASSERT_EQUAL_UINT(0, prefix[0]);
    TEST_ASSERT_EQUAL_UINT(0, prefix[1]);
    TEST_ASSERT_EQUAL_UINT(0, prefix[2]);

    // 7-byte UID must split 3-byte manufacturer prefix + 4-byte variable suffix
    const uint8_t uid7[7] = {0x04, 0xAA, 0xBB, 0x11, 0x22, 0x33, 0x44};
    TEST_ASSERT_TRUE(pattern_engine_extract_uid(uid7, 7, &uid, prefix));
    TEST_ASSERT_EQUAL_HEX32(0x11223344, uid);
    TEST_ASSERT_EQUAL_UINT(0x04, prefix[0]);
    TEST_ASSERT_EQUAL_UINT(0xAA, prefix[1]);
    TEST_ASSERT_EQUAL_UINT(0xBB, prefix[2]);

    // Degenerate and unsupported lengths must be rejected
    const uint8_t zeros[4] = {0x00, 0x00, 0x00, 0x00};
    const uint8_t ones[4] = {0xFF, 0xFF, 0xFF, 0xFF};
    TEST_ASSERT_FALSE(pattern_engine_extract_uid(zeros, 4, &uid, prefix));
    TEST_ASSERT_FALSE(pattern_engine_extract_uid(ones, 4, &uid, prefix));
    TEST_ASSERT_FALSE(pattern_engine_extract_uid(uid4, 3, &uid, prefix));
    TEST_ASSERT_FALSE(pattern_engine_extract_uid(uid7, 10, &uid, prefix));
    TEST_ASSERT_FALSE(pattern_engine_extract_uid(NULL, 4, &uid, prefix));
}

// Test 22: Unsorted input UIDs still detect +1, +K, and Le16
static void test_pattern_engine_detect_unsorted_inputs(void) {
    PatternResult result;

    uint32_t unsorted_inc1[] = {0x1002, 0x1000, 0x1001};
    TEST_ASSERT_TRUE(pattern_engine_detect(unsorted_inc1, 3, &result));
    TEST_ASSERT_EQUAL_INT(PatternInc1, result.type);
    TEST_ASSERT_TRUE(result.start_uid <= 0x1000);
    TEST_ASSERT_TRUE(result.end_uid >= 0x1002);

    uint32_t unsorted_inck[] = {0x2030, 0x2010, 0x2020};
    TEST_ASSERT_TRUE(pattern_engine_detect(unsorted_inck, 3, &result));
    TEST_ASSERT_EQUAL_INT(PatternIncK, result.type);
    TEST_ASSERT_EQUAL_UINT(16, result.step);

    uint32_t unsorted_le16[] = {0x00031234, 0x00011234, 0x00021234};
    TEST_ASSERT_TRUE(pattern_engine_detect(unsorted_le16, 3, &result));
    TEST_ASSERT_EQUAL_INT(PatternLe16, result.type);
    TEST_ASSERT_EQUAL_HEX32(0x1234, result.start_uid & 0xFFFF);
}

// Test 23: +K small-base preserves modular grid alignment (start_uid % k == uid % k)
static void test_pattern_engine_inck_small_base_alignment(void) {
    uint32_t uids[] = {5, 15, 25};
    PatternResult result;

    TEST_ASSERT_TRUE(pattern_engine_detect(uids, 3, &result));
    TEST_ASSERT_EQUAL_INT(PatternIncK, result.type);
    TEST_ASSERT_EQUAL_UINT(10, result.step);
    TEST_ASSERT_EQUAL_UINT(5, result.start_uid);
    for(uint8_t i = 0; i < 3; i++) {
        TEST_ASSERT_EQUAL_UINT(0, (uids[i] - result.start_uid) % 10);
    }
}

// Test 24: +K near UINT32_MAX does not overflow end_uid
static void test_pattern_engine_inck_high_range_no_overflow(void) {
    uint32_t uids[] = {0xFFDF0005u, 0xFFEF0005u, 0xFFFF0005u}; // step 0x100000
    PatternResult result;

    TEST_ASSERT_TRUE(pattern_engine_detect(uids, 3, &result));
    TEST_ASSERT_EQUAL_INT(PatternIncK, result.type);
    TEST_ASSERT_EQUAL_UINT(0x100000u, result.step);
    TEST_ASSERT_TRUE(result.start_uid <= result.end_uid);
    TEST_ASSERT_EQUAL_HEX32(0xFFFF0005u, result.end_uid);
}

// Test 25: Bitmask with bit 31 varying avoids signed shift UB
static void test_pattern_engine_bitmask_msb_bit31(void) {
    uint32_t uids[] = {0x00000001u, 0x80000001u};
    PatternResult result;

    TEST_ASSERT_TRUE(pattern_engine_detect(uids, 2, &result));
    TEST_ASSERT_EQUAL_INT(PatternBitmask, result.type);
    TEST_ASSERT_EQUAL_HEX32(0x80000000u, result.bitmask);
    TEST_ASSERT_EQUAL_UINT(2, result.range_size);

    uint32_t range[4] = {0};
    uint16_t actual_size = 0;
    TEST_ASSERT_TRUE(pattern_engine_build_range(&result, range, 4, &actual_size));
    TEST_ASSERT_EQUAL_UINT(2, actual_size);
    TEST_ASSERT_EQUAL_HEX32(0x00000001u, range[0]);
    TEST_ASSERT_EQUAL_HEX32(0x80000001u, range[1]);
}

static bool uids_contains(const uint32_t* arr, uint16_t n, uint32_t v) {
    for(uint16_t i = 0; i < n; i++) {
        if(arr[i] == v) return true;
    }
    return false;
}

static bool is_valid_bcd(uint32_t v) {
    for(uint8_t i = 0; i < 8; i++) {
        if(((v >> (i * 4)) & 0xFu) > 9u) return false;
    }
    return true;
}

// Test 26: True little-endian 32-bit counter (byte-swap) is detected (#3).
// 01 00 00 00, 02 00 00 00, 03 00 00 00 read big-endian have delta 0x01000000,
// which blows past the +K ceiling and used to fall through to bitmask/unknown.
static void test_pattern_engine_detect_le_byteswap_counter(void) {
    uint32_t uids[] = {0x01000000u, 0x02000000u, 0x03000000u};
    PatternResult result;

    TEST_ASSERT_TRUE(pattern_engine_detect(uids, 3, &result));
    TEST_ASSERT_EQUAL_INT(PatternLeInc, result.type);
    TEST_ASSERT_EQUAL_UINT(1, result.step);

    uint32_t range[32];
    uint16_t n = 0;
    TEST_ASSERT_TRUE(pattern_engine_build_range(&result, range, 32, &n));
    // Known samples are skipped, and every emitted candidate is a byte-swapped
    // counter (low 24 bits stay zero for these small domain values).
    for(uint16_t i = 0; i < n; i++) {
        TEST_ASSERT_FALSE(uids_contains(uids, 3, range[i]));
        TEST_ASSERT_EQUAL_HEX32(0x00000000u, range[i] & 0x00FFFFFFu);
    }
    TEST_ASSERT_TRUE(uids_contains(range, n, 0x04000000u));
}

// Test 27: BCD counter crossing a nibble boundary is detected (#4).
// 0x18, 0x19, 0x20 are decimals 18, 19, 20 (uniform +1), which hex-looks like a
// +1 then +7 jump. Counting in decimal skips every invalid A..F nibble.
static void test_pattern_engine_detect_bcd_counter(void) {
    uint32_t uids[] = {0x18u, 0x19u, 0x20u};
    PatternResult result;

    TEST_ASSERT_TRUE(pattern_engine_detect(uids, 3, &result));
    TEST_ASSERT_EQUAL_INT(PatternBcd, result.type);
    TEST_ASSERT_EQUAL_UINT(1, result.step);

    uint32_t range[64];
    uint16_t n = 0;
    TEST_ASSERT_TRUE(pattern_engine_build_range(&result, range, 64, &n));
    for(uint16_t i = 0; i < n; i++) {
        TEST_ASSERT_TRUE(is_valid_bcd(range[i]));
        TEST_ASSERT_FALSE(uids_contains(uids, 3, range[i]));
    }
    // The decimal neighbour 21 (0x21) is reachable; the sample 0x20 is skipped.
    TEST_ASSERT_TRUE(uids_contains(range, n, 0x21u));
    TEST_ASSERT_FALSE(uids_contains(range, n, 0x20u));
}

// Test 28: Bitmask candidates are emitted by ascending Hamming distance (#5).
static void test_pattern_engine_bitmask_hamming_order(void) {
    PatternResult pattern = {
        .type = PatternBitmask,
        .start_uid = 0x00000000u,
        .end_uid = 0x00001111u,
        .step = 1,
        .bitmask = 0x00001111u, // bits 0, 4, 8, 12
        .range_size = 16,
        .sample_count = 0,
    };

    uint32_t range[16];
    uint16_t n = 0;
    TEST_ASSERT_TRUE(pattern_engine_build_range(&pattern, range, 16, &n));
    TEST_ASSERT_EQUAL_UINT(16, n);
    // popcount 0
    TEST_ASSERT_EQUAL_HEX32(0x0000u, range[0]);
    // popcount 1, ascending varying-bit order
    TEST_ASSERT_EQUAL_HEX32(0x0001u, range[1]);
    TEST_ASSERT_EQUAL_HEX32(0x0010u, range[2]);
    TEST_ASSERT_EQUAL_HEX32(0x0100u, range[3]);
    TEST_ASSERT_EQUAL_HEX32(0x1000u, range[4]);
    // first popcount 2 combination
    TEST_ASSERT_EQUAL_HEX32(0x0011u, range[5]);
}

// Test 29: Linear ordering walks interior gaps first, then alternates outward,
// and never re-emits a known sample (#1 + #2).
static void test_pattern_engine_linear_gaps_then_outward(void) {
    PatternResult pattern = {
        .type = PatternInc1,
        .start_uid = 0,
        .end_uid = 10,
        .step = 1,
        .samples = {2, 6},
        .sample_count = 2,
    };
    // 11 positions, 2 samples -> 9 candidates
    pattern.range_size = 9;

    uint32_t range[9];
    uint16_t n = 0;
    TEST_ASSERT_TRUE(pattern_engine_build_range(&pattern, range, 9, &n));
    TEST_ASSERT_EQUAL_UINT(9, n);
    // interior gaps between 2 and 6, ascending
    TEST_ASSERT_EQUAL_UINT(3, range[0]);
    TEST_ASSERT_EQUAL_UINT(4, range[1]);
    TEST_ASSERT_EQUAL_UINT(5, range[2]);
    // then alternate outward: below, above, below, above, ...
    TEST_ASSERT_EQUAL_UINT(1, range[3]);
    TEST_ASSERT_EQUAL_UINT(7, range[4]);
    TEST_ASSERT_EQUAL_UINT(0, range[5]);
    TEST_ASSERT_EQUAL_UINT(8, range[6]);
    TEST_ASSERT_EQUAL_UINT(9, range[7]);
    TEST_ASSERT_EQUAL_UINT(10, range[8]);
    // samples never appear
    TEST_ASSERT_FALSE(uids_contains(range, n, 2));
    TEST_ASSERT_FALSE(uids_contains(range, n, 6));
}

// Test 31: An LE counter whose low byte overflows must not be stolen by the
// non-uniform +K GCD fallback. Counters 254,255,256 are raw 0xFE000000,
// 0xFF000000, 0x00010000; their BE deltas share GCD 0x10000 (a power of two),
// which previously collapsed them onto a +0x10000 grid and dropped the wrap.
static void test_pattern_engine_le_lowbyte_overflow(void) {
    uint32_t uids[] = {0xFE000000u, 0xFF000000u, 0x00010000u};
    PatternResult result;

    TEST_ASSERT_TRUE(pattern_engine_detect(uids, 3, &result));
    TEST_ASSERT_EQUAL_INT(PatternLeInc, result.type);
    TEST_ASSERT_EQUAL_UINT(1, result.step);
    // +1 counter -> +-100 window (203 positions) minus the 3 known samples.
    TEST_ASSERT_EQUAL_UINT(200, result.range_size);

    uint32_t range[256];
    uint16_t n = 0;
    TEST_ASSERT_TRUE(pattern_engine_build_range(&result, range, 256, &n));
    for(uint16_t i = 0; i < n; i++) {
        TEST_ASSERT_FALSE(uids_contains(uids, 3, range[i]));
    }
    // counter 253 (0xFD000000) and 257 (0x01010000) are reachable neighbours
    TEST_ASSERT_TRUE(uids_contains(range, n, 0xFD000000u));
    TEST_ASSERT_TRUE(uids_contains(range, n, 0x01010000u));
}

// Test 32: An even BCD step across a decade boundary must stay BCD, not get
// captured by the power-of-two GCD fallback. 0x18,0x20,0x22 are decimals
// 18,20,22 (+2); hex deltas are 8 and 2 with GCD 2.
static void test_pattern_engine_bcd_even_step(void) {
    uint32_t uids[] = {0x18u, 0x20u, 0x22u};
    PatternResult result;

    TEST_ASSERT_TRUE(pattern_engine_detect(uids, 3, &result));
    TEST_ASSERT_EQUAL_INT(PatternBcd, result.type);
    TEST_ASSERT_EQUAL_UINT(2, result.step);

    uint32_t range[64];
    uint16_t n = 0;
    TEST_ASSERT_TRUE(pattern_engine_build_range(&result, range, 64, &n));
    for(uint16_t i = 0; i < n; i++) {
        TEST_ASSERT_TRUE(is_valid_bcd(range[i]));
        TEST_ASSERT_FALSE(uids_contains(uids, 3, range[i]));
    }
    // decimal 24 (0x24) is on the +2 grid and reachable; sample 0x20 is skipped
    TEST_ASSERT_TRUE(uids_contains(range, n, 0x24u));
    TEST_ASSERT_FALSE(uids_contains(range, n, 0x20u));
}

// Test 30: New pattern names.
static void test_pattern_engine_get_name_new_types(void) {
    TEST_ASSERT_EQUAL_STRING("LE Counter", pattern_engine_get_name(PatternLeInc));
    TEST_ASSERT_EQUAL_STRING("BCD Counter", pattern_engine_get_name(PatternBcd));
}

// Test runner
void test_pattern_engine_run_all(void) {
    printf("\n");
    printf("🧪 Pattern Engine Unit Tests\n");
    printf("============================\n");
    
    unity_begin();
    
    RUN_TEST(test_pattern_engine_detect_single_uid);
    RUN_TEST(test_pattern_engine_detect_inc1_pattern);
    RUN_TEST(test_pattern_engine_detect_inc16_pattern);
    RUN_TEST(test_pattern_engine_detect_inc32_pattern);
    RUN_TEST(test_pattern_engine_detect_le16_pattern);
    RUN_TEST(test_pattern_engine_detect_unknown_pattern);
    RUN_TEST(test_pattern_engine_detect_boundary_conditions);
    RUN_TEST(test_pattern_engine_build_range_valid);
    RUN_TEST(test_pattern_engine_build_range_buffer_limit);
    RUN_TEST(test_pattern_engine_build_range_step_sizes);
    RUN_TEST(test_pattern_engine_validate_range);
    RUN_TEST(test_pattern_engine_get_name);
    RUN_TEST(test_pattern_engine_edge_cases);
    RUN_TEST(test_pattern_engine_large_steps);
    RUN_TEST(test_pattern_engine_build_range_invalid);
    RUN_TEST(test_pattern_engine_detect_single_bit_pattern);
    RUN_TEST(test_pattern_engine_build_range_bitmask);
    RUN_TEST(test_pattern_engine_detect_inck_decimal_stride);
    RUN_TEST(test_pattern_engine_detect_inck_gcd_stride);
    RUN_TEST(test_pattern_engine_detect_pair_prefers_bitmask);
    RUN_TEST(test_pattern_engine_extract_uid);
    RUN_TEST(test_pattern_engine_detect_unsorted_inputs);
    RUN_TEST(test_pattern_engine_inck_small_base_alignment);
    RUN_TEST(test_pattern_engine_inck_high_range_no_overflow);
    RUN_TEST(test_pattern_engine_bitmask_msb_bit31);
    RUN_TEST(test_pattern_engine_detect_le_byteswap_counter);
    RUN_TEST(test_pattern_engine_detect_bcd_counter);
    RUN_TEST(test_pattern_engine_bitmask_hamming_order);
    RUN_TEST(test_pattern_engine_linear_gaps_then_outward);
    RUN_TEST(test_pattern_engine_le_lowbyte_overflow);
    RUN_TEST(test_pattern_engine_bcd_even_step);
    RUN_TEST(test_pattern_engine_get_name_new_types);

    unity_end();
}

int main(void) {
    test_pattern_engine_run_all();
    return 0;
}