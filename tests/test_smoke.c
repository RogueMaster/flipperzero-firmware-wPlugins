#include "include/domain/version_info.h"

#include <assert.h>
#include <stdio.h>

static void test_parses_valid_semver(void) {
    int major = -1, minor = -1, patch = -1;
    assert(gurpil_version_parse("0.1.0", &major, &minor, &patch));
    assert(major == 0 && minor == 1 && patch == 0);

    assert(gurpil_version_parse("12.34.5", &major, &minor, &patch));
    assert(major == 12 && minor == 34 && patch == 5);
}

static void test_parses_the_digit_range_ends(void) {
    int major = -1, minor = -1, patch = -1;
    assert(gurpil_version_parse("0.9.9", &major, &minor, &patch));
    assert(major == 0 && minor == 9 && patch == 9);
    assert(!gurpil_version_parse("1.2.:", &major, &minor, &patch));
    assert(!gurpil_version_parse("1./.3", &major, &minor, &patch));
}

int main(void) {
    test_parses_valid_semver();
    printf("test_parses_valid_semver: PASS\n");

    test_parses_the_digit_range_ends();
    printf("test_parses_the_digit_range_ends: PASS\n");

    return 0;
}
