#include "ck42x_combo.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;

static void expect(const char* name, int ok) {
    if(!ok) {
        printf("FAIL: %s\n", name);
        failures++;
    }
}

static void test_symbols_are_ten_distinct(void) {
    char seen[2 * CkComboButtonCount];
    size_t n = 0;
    for(int b = 0; b < CkComboButtonCount; b++) {
        for(int held = 0; held < 2; held++) {
            char s = ck_combo_symbol((CkComboButton)b, held);
            expect("symbol is printable", s >= 'A' && s <= 'z');
            for(size_t i = 0; i < n; i++)
                expect("symbols distinct", seen[i] != s);
            seen[n++] = s;
        }
    }
    expect("ten symbols", n == 10);
    expect("tap is lowercase", ck_combo_symbol(CkComboUp, false) == 'u');
    expect("hold is uppercase", ck_combo_symbol(CkComboOk, true) == 'O');
    expect("unknown button", ck_combo_symbol(CkComboButtonCount, false) == 0);
}

static void test_push_pop_clear(void) {
    CkCombo combo;
    memset(&combo, 0, sizeof(combo));
    expect("pop empty", !ck_combo_pop(&combo));
    expect("push", ck_combo_push(&combo, CkComboLeft, false));
    expect("push hold", ck_combo_push(&combo, CkComboRight, true));
    expect("moves string", strcmp(combo.moves, "lR") == 0);
    expect("pop", ck_combo_pop(&combo) && combo.length == 1 && strcmp(combo.moves, "l") == 0);

    for(unsigned i = combo.length; i < CK_COMBO_MAX_LEN; i++)
        expect("fill", ck_combo_push(&combo, CkComboOk, false));
    expect("full stops", !ck_combo_push(&combo, CkComboUp, false));
    expect(
        "full length",
        combo.length == CK_COMBO_MAX_LEN && strlen(combo.moves) == CK_COMBO_MAX_LEN);
    expect("pop from full", ck_combo_pop(&combo));
    expect("bad button refused", !ck_combo_push(&combo, CkComboButtonCount, false));

    ck_combo_clear(&combo);
    expect("cleared length", combo.length == 0);
    for(size_t i = 0; i < sizeof(combo.moves); i++)
        expect("cleared bytes", combo.moves[i] == 0);
}

static void test_new_combo_policy(void) {
    expect("null", !ck_combo_string_ok_for_new(NULL));
    expect("too short", !ck_combo_string_ok_for_new("udlroUD"));
    expect("min ok", ck_combo_string_ok_for_new("udlroUDL"));
    expect("max ok", ck_combo_string_ok_for_new("udlrouDLROud"));
    expect("too long", !ck_combo_string_ok_for_new("udlrouDLROudl"));
    expect("foreign char", !ck_combo_string_ok_for_new("udlroUD1"));
    /* 10 symbols: 8 moves is 10^8 tries for someone grinding a stolen Flipper's enclave. */
    expect("space search", CK_COMBO_MIN_LEN >= 8);
}

static void test_backoff(void) {
    for(uint32_t f = 0; f <= CK_COMBO_FREE_FAILS; f++)
        expect("free tries", ck_combo_backoff_ms(f) == 0);
    expect(
        "first cool-off",
        ck_combo_backoff_ms(CK_COMBO_FREE_FAILS + 1) == CK_COMBO_BACKOFF_BASE_MS);
    expect(
        "doubles", ck_combo_backoff_ms(CK_COMBO_FREE_FAILS + 2) == 2 * CK_COMBO_BACKOFF_BASE_MS);
    expect("capped", ck_combo_backoff_ms(CK_COMBO_FREE_FAILS + 20) == CK_COMBO_BACKOFF_MAX_MS);
    expect("no overflow", ck_combo_backoff_ms(0xFFFFFFFFU) == CK_COMBO_BACKOFF_MAX_MS);
    uint32_t last = 0;
    for(uint32_t f = 0; f < 40; f++) {
        uint32_t wait = ck_combo_backoff_ms(f);
        expect("monotonic", wait >= last);
        last = wait;
    }
}

static void test_tones_rise_and_hide_keys(void) {
    for(uint8_t i = 1; i < CK_COMBO_TONE_COUNT; i++)
        expect("tones rise", ck_combo_tone_hz(i) > ck_combo_tone_hz(i - 1));
    expect("tone clamps", ck_combo_tone_hz(200) == ck_combo_tone_hz(CK_COMBO_TONE_COUNT - 1));
    expect("audible range", ck_combo_tone_hz(0) >= 200 && ck_combo_tone_hz(255) <= 4000);
}

int main(void) {
    test_symbols_are_ten_distinct();
    test_push_pop_clear();
    test_new_combo_policy();
    test_backoff();
    test_tones_rise_and_hide_keys();
    if(failures) {
        printf("%d combo test(s) failed\n", failures);
        return EXIT_FAILURE;
    }
    printf("combo tests OK\n");
    return EXIT_SUCCESS;
}
