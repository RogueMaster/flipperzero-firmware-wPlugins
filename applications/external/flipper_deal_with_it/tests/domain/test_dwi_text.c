#include "include/domain/dwi_text.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_utf8_outside_latin1_fails(void) {
    char out[16];
    assert(!dwi_utf8_to_latin1("caf\xE2\x80\x9C", out, sizeof(out)));
    assert(!dwi_utf8_to_latin1("\xF0\x9F\x98\x8E", out, sizeof(out)));
    assert(!dwi_utf8_to_latin1("\xC1\xA1", out, sizeof(out)));
    assert(!dwi_utf8_to_latin1("\x80", out, sizeof(out)));
}

static void test_truncated_sequence_fails(void) {
    char out[16];
    assert(!dwi_utf8_to_latin1("ab\xC3", out, sizeof(out)));
    assert(strcmp(out, "ab") == 0);
    assert(memchr(out, '\0', sizeof(out)) != NULL);
}

static void test_out_cap_respected(void) {
    char out[8];
    memset(out, 'x', sizeof(out));
    assert(!dwi_utf8_to_latin1("hello", out, 4));
    assert(memchr(out, '\0', 4) != NULL);
}

static void test_latin1_to_utf8_roundtrip(void) {
    const char* utf8 = "\xC2\xBF\xC3\x91"
                       "and\xC3\xBA? \xC2\xA1Ol\xC3\xA9!";
    char latin1[32];
    char back[32];
    assert(dwi_utf8_to_latin1(utf8, latin1, sizeof(latin1)));
    assert(dwi_latin1_to_utf8(latin1, back, sizeof(back)));
    assert(strcmp(back, utf8) == 0);
    assert(dwi_latin1_to_utf8("\x80", back, sizeof(back)));
    assert(strcmp(back, "\xC2\x80") == 0);
}

static void test_latin1_to_utf8_needs_room_for_two_bytes(void) {
    char out[8];
    memset(out, 'x', sizeof(out));
    assert(!dwi_latin1_to_utf8("a\xF1", out, 3));
    assert(strcmp(out, "a") == 0);
    assert(dwi_latin1_to_utf8("a\xF1", out, 4));
    assert(strcmp(out, "a\xC3\xB1") == 0);
}

static void test_latin1_upper(void) {
    assert(dwi_latin1_upper('a') == 'A');
    assert(dwi_latin1_upper('z') == 'Z');
    assert(dwi_latin1_upper('\xE1') == '\xC1');
    assert(dwi_latin1_upper('\xF1') == '\xD1');
    assert(dwi_latin1_upper('\xFE') == '\xDE');
    assert(dwi_latin1_upper('\xE0') == '\xC0');
}

static void test_latin1_upper_leaves_the_rest_alone(void) {
    assert(dwi_latin1_upper('A') == 'A');
    assert(dwi_latin1_upper('1') == '1');
    assert(dwi_latin1_upper(' ') == ' ');
    assert(dwi_latin1_upper('\xBF') == '\xBF');
    assert(dwi_latin1_upper('\xF7') == '\xF7');
    assert(dwi_latin1_upper('\xDF') == '\xDF');
    assert(dwi_latin1_upper('\xFF') == '\xFF');
    assert(dwi_latin1_upper('\xC1') == '\xC1');
}

int main(void) {
    test_utf8_outside_latin1_fails();
    test_truncated_sequence_fails();
    test_out_cap_respected();
    test_latin1_to_utf8_roundtrip();
    test_latin1_to_utf8_needs_room_for_two_bytes();
    test_latin1_upper();
    test_latin1_upper_leaves_the_rest_alone();
    printf("test_dwi_text: all passed\n");
    return 0;
}
