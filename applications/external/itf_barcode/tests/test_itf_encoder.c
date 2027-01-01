/* PC test, see README.md for the build command */
#include "itf_encoder.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;

#define CHECK(cond)                                                \
    do {                                                           \
        if(!(cond)) {                                              \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                            \
        }                                                          \
    } while(0)

static void check_pattern(const char* digits, const char* expected) {
    ItfCode code;
    char actual[256] = {0};
    size_t pos = 0;

    CHECK(itf_encode(digits, &code) == ItfStatusOk);
    for(size_t i = 0; i < code.count; i++) {
        for(size_t px = 0; px < code.elements[i]; px++) {
            actual[pos++] = (i % 2 == 0) ? '1' : '0';
        }
    }
    CHECK(pos == code.width);
    CHECK(code.width == 8 + 14 * (strlen(digits) / 2));
    if(strcmp(actual, expected) != 0) {
        printf("FAIL %s\n  expected %s\n  actual   %s\n", digits, expected, actual);
        failures++;
    }
}

static size_t narrow_for(const char* digits) {
    ItfCode code;
    CHECK(itf_encode(digits, &code) == ItfStatusOk);
    size_t narrow = itf_narrow_px(&code, 128);
    size_t margin = (128 - code.width * narrow) / 2;
    CHECK(margin >= ITF_QUIET_ZONE * narrow);
    return narrow;
}

int main(void) {
    ItfCode code;

    check_pattern("1234", "101011010010101100110110100101001101");
    check_pattern(
        "41731101435503",
        "1010100101101011001001001011011011001010101100100101101101001001001101011011001011001010100100110110101101");

    CHECK(itf_encode("", &code) == ItfStatusEmpty);
    CHECK(itf_encode(NULL, &code) == ItfStatusEmpty);
    CHECK(itf_encode("123", &code) == ItfStatusOddLength);
    CHECK(itf_encode("1234567890123456", &code) == ItfStatusTooLong);
    CHECK(itf_encode("123456789012345", &code) == ItfStatusTooLong);
    CHECK(itf_encode("12a4", &code) == ItfStatusNotNumeric);
    CHECK(itf_encode("12 4", &code) == ItfStatusNotNumeric);
    CHECK(itf_encode("-123", &code) == ItfStatusNotNumeric);

    /* Leading zeros are significant */
    CHECK(itf_encode("00000000000001", &code) == ItfStatusOk);
    CHECK(code.width == 106);

    /* 2 px only when the 10X quiet zone still fits on a 128 px screen */
    CHECK(narrow_for("12") == 2);
    CHECK(narrow_for("1234") == 2);
    CHECK(narrow_for("123456") == 1);
    CHECK(narrow_for("41731101435503") == 1);

    if(failures) {
        printf("%d FAILURES\n", failures);
    } else {
        printf("ALL TESTS PASSED\n");
    }
    return failures != 0;
}
