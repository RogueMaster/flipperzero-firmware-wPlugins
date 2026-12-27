// Host test for mt_morse. Built by run_tests.sh.
// SPDX-License-Identifier: GPL-3.0-only
#include "../src/mt_morse.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static MtMorseKeyer keyer;
static char got[64];

// Keys text the way a hand would at a dot length, slack being how far off each timing
// is (a fraction of a dot, alternating early and late), and collects what comes out.
static void key(const char* text, uint32_t dot, double slack) {
    size_t n = 0;
    int flip = 1;
    for(const char* p = text; *p; p++) {
        if(*p == ' ') {
            // a word gap: 7 dots up in all, the idle calls see it grow
            for(uint32_t t = 0; t <= 7 * dot; t += dot / 4) {
                char c = mt_morse_key_idle(&keyer, t);
                if(c) got[n++] = c;
            }
            continue;
        }
        const char* code = mt_morse_code(*p);
        assert(code);
        for(const char* s = code; *s; s++) {
            mt_morse_key_down(&keyer);
            uint32_t held = (uint32_t)((*s == '-' ? 3 : 1) * dot * (1 + flip * slack));
            flip = -flip;
            mt_morse_key_up(&keyer, held);
            // the gap after a symbol: one dot, nothing finishes
            assert(mt_morse_key_idle(&keyer, (uint32_t)(dot * (1 + slack))) == 0);
        }
        // the letter gap
        for(uint32_t t = 0; t <= 3 * dot; t += dot / 4) {
            char c = mt_morse_key_idle(&keyer, t);
            if(c) got[n++] = c;
        }
    }
    for(uint32_t t = 0; t <= 8 * dot; t += dot / 4) {
        char c = mt_morse_key_idle(&keyer, t);
        if(c) got[n++] = c;
    }
    got[n] = '\0';
}

int main(void) {
    assert(mt_morse_dot_ms(12) == 100 && mt_morse_dot_ms(20) == 60);
    assert(strcmp(mt_morse_code('S'), "...") == 0 && strcmp(mt_morse_code('0'), "-----") == 0);
    assert(mt_morse_code('#') == NULL && mt_morse_code(' ') == NULL);
    assert(mt_morse_char(".-.-.-") == '.' && mt_morse_char("........") == 0);

    // at the set speed, a little sloppy
    mt_morse_keyer_init(&keyer, 12);
    key("sos at camp", 100, 0.2);
    assert(strcmp(got, "sos at camp ") == 0);
    // a hand much faster than set (18 wpm against 12), and it follows
    mt_morse_keyer_init(&keyer, 12);
    key("paris paris", 67, 0.15);
    if(strcmp(got, "paris paris ") != 0) printf("got \"%s\" dot %u\n", got, keyer.dot_ms);
    assert(strcmp(got, "paris paris ") == 0);
    assert(keyer.dot_ms < 80);
    // and slower (8 wpm)
    mt_morse_keyer_init(&keyer, 12);
    key("73 de k1abc", 150, 0.1);
    assert(strcmp(got, "73 de k1abc ") == 0);
    // figures and punctuation
    mt_morse_keyer_init(&keyer, 15);
    key("eta 5m?", 80, 0.1);
    assert(strcmp(got, "eta 5m? ") == 0);
    // a code that is nothing (eight dots, an error in Morse) is a '?', once
    mt_morse_keyer_init(&keyer, 12);
    for(int i = 0; i < 9; i++)
        mt_morse_key_up(&keyer, 100);
    assert(mt_morse_key_idle(&keyer, 300) == '?');
    assert(mt_morse_key_idle(&keyer, 300) == 0);
    // nothing comes out while the key is down, however long
    mt_morse_key_down(&keyer);
    assert(mt_morse_key_idle(&keyer, 5000) == 0);
    // the estimate stays within reach of the set speed, whatever the hand does
    mt_morse_keyer_init(&keyer, 12);
    for(int i = 0; i < 50; i++)
        mt_morse_key_up(&keyer, 5);
    assert(keyer.dot_ms == 50);
    for(int i = 0; i < 50; i++)
        mt_morse_key_up(&keyer, 5000);
    assert(keyer.dot_ms == 200);

    // sending: "a e" at 100 ms: dot, gap, dash, word gap, dot
    MtMorseElement e[64];
    size_t n = mt_morse_encode("A e", 100, e, 64);
    assert(n == 5);
    assert(e[0].on && e[0].ms == 100 && !e[1].on && e[1].ms == 100);
    assert(e[2].on && e[2].ms == 300 && !e[3].on && e[3].ms == 700);
    assert(e[4].on && e[4].ms == 100);
    // letters: a letter gap; spaces at the ends and doubled, and characters with no code,
    // say nothing
    n = mt_morse_encode("  t#t  ", 50, e, 64);
    assert(n == 3 && e[1].ms == 150);
    n = mt_morse_encode("t  t", 50, e, 64);
    assert(n == 3 && e[1].ms == 350);
    assert(mt_morse_encode("", 50, e, 64) == 0 && mt_morse_encode("###", 50, e, 64) == 0);
    // never past the end
    n = mt_morse_encode("sos sos sos", 50, e, 7);
    assert(n == 7);
    // and back: what is sent keys back to the same text
    n = mt_morse_encode("cq dx", 100, e, 64);
    mt_morse_keyer_init(&keyer, 12);
    size_t k = 0;
    for(size_t i = 0; i < n; i++) {
        if(e[i].on) {
            mt_morse_key_down(&keyer);
            mt_morse_key_up(&keyer, e[i].ms);
        } else {
            for(uint32_t t = 0; t <= e[i].ms; t += 25) {
                char c = mt_morse_key_idle(&keyer, t);
                if(c) got[k++] = c;
            }
        }
    }
    for(uint32_t t = 0; t <= 800; t += 25) {
        char c = mt_morse_key_idle(&keyer, t);
        if(c) got[k++] = c;
    }
    got[k] = '\0';
    assert(strcmp(got, "cq dx ") == 0);

    printf("test_morse: ok\n");
    return 0;
}
