// SPDX-License-Identifier: GPL-3.0-only
#include "mt_morse.h"

#include <string.h>

typedef struct {
    char c;
    const char* code;
} MtMorseEntry;

// ITU-R M.1677-1: letters, figures and the punctuation it gives.
static const MtMorseEntry mt_morse_table[] = {
    {'a', ".-"},     {'b', "-..."},   {'c', "-.-."},    {'d', "-.."},    {'e', "."},
    {'f', "..-."},   {'g', "--."},    {'h', "...."},    {'i', ".."},     {'j', ".---"},
    {'k', "-.-"},    {'l', ".-.."},   {'m', "--"},      {'n', "-."},     {'o', "---"},
    {'p', ".--."},   {'q', "--.-"},   {'r', ".-."},     {'s', "..."},    {'t', "-"},
    {'u', "..-"},    {'v', "...-"},   {'w', ".--"},     {'x', "-..-"},   {'y', "-.--"},
    {'z', "--.."},   {'1', ".----"},  {'2', "..---"},   {'3', "...--"},  {'4', "....-"},
    {'5', "....."},  {'6', "-...."},  {'7', "--..."},   {'8', "---.."},  {'9', "----."},
    {'0', "-----"},  {'.', ".-.-.-"}, {',', "--..--"},  {'?', "..--.."}, {'\'', ".----."},
    {'!', "-.-.--"}, {'/', "-..-."},  {'(', "-.--."},   {')', "-.--.-"}, {'&', ".-..."},
    {':', "---..."}, {';', "-.-.-."}, {'=', "-...-"},   {'+', ".-.-."},  {'-', "-....-"},
    {'_', "..--.-"}, {'"', ".-..-."}, {'$', "...-..-"}, {'@', ".--.-."},
};

#define MT_MORSE_ENTRIES (sizeof(mt_morse_table) / sizeof(mt_morse_table[0]))

uint16_t mt_morse_dot_ms(uint8_t wpm) {
    if(wpm < 1) wpm = 1;
    return (uint16_t)(1200 / wpm);
}

const char* mt_morse_code(char c) {
    if(c >= 'A' && c <= 'Z') c = (char)(c + 32);
    for(size_t i = 0; i < MT_MORSE_ENTRIES; i++) {
        if(mt_morse_table[i].c == c) return mt_morse_table[i].code;
    }
    return NULL;
}

char mt_morse_char(const char* code) {
    for(size_t i = 0; i < MT_MORSE_ENTRIES; i++) {
        if(strcmp(mt_morse_table[i].code, code) == 0) return mt_morse_table[i].c;
    }
    return 0;
}

// ---- keying

void mt_morse_keyer_init(MtMorseKeyer* keyer, uint8_t wpm) {
    memset(keyer, 0, sizeof(*keyer));
    keyer->dot_ms = mt_morse_dot_ms(wpm);
    // A hand runs a little fast or slow: from half to twice the set speed.
    keyer->min_dot_ms = keyer->dot_ms / 2;
    keyer->max_dot_ms = (uint16_t)(keyer->dot_ms * 2);
}

void mt_morse_key_down(MtMorseKeyer* keyer) {
    keyer->down = true;
}

// Follow the hand: what one press says a dot is, a quarter of the way.
static void mt_morse_learn(MtMorseKeyer* keyer, uint32_t held_ms, bool dash) {
    uint32_t seen = dash ? held_ms / 3 : held_ms;
    uint32_t dot = (3u * keyer->dot_ms + seen) / 4;
    if(dot < keyer->min_dot_ms) dot = keyer->min_dot_ms;
    if(dot > keyer->max_dot_ms) dot = keyer->max_dot_ms;
    keyer->dot_ms = (uint16_t)dot;
}

void mt_morse_key_up(MtMorseKeyer* keyer, uint32_t held_ms) {
    keyer->down = false;
    if(held_ms > UINT16_MAX) held_ms = UINT16_MAX;
    // A dot or a dash: the line between is two dots (the middle of one and three); but
    // a press twice as long as one before it in this character is a dash, and one half as
    // long a dot, whatever the estimate says.
    bool dash = held_ms >= 2u * keyer->dot_ms;
    for(uint8_t i = 0; i < keyer->count && i < MT_MORSE_MAX_SYMBOLS; i++) {
        if(held_ms >= 2u * keyer->held[i]) dash = true;
        if(2u * held_ms <= keyer->held[i]) dash = false;
    }
    mt_morse_learn(keyer, held_ms, dash);
    if(keyer->count < MT_MORSE_MAX_SYMBOLS) {
        keyer->held[keyer->count] = (uint16_t)held_ms;
        keyer->symbols[keyer->count++] = dash ? '-' : '.';
        keyer->symbols[keyer->count] = '\0';
    } else {
        keyer->count = MT_MORSE_MAX_SYMBOLS + 1; // too long to be anything: '?' at the gap
    }
    keyer->letter_open = true;
}

// The character is done. Where its own presses clearly come in two lengths, they say
// better than the estimate which are dots and which dashes: a hand off the set speed is
// read right from its first letter.
static void mt_morse_settle(MtMorseKeyer* keyer) {
    if(keyer->count > MT_MORSE_MAX_SYMBOLS || !keyer->count) return;
    uint16_t shortest = UINT16_MAX, longest = 0;
    for(uint8_t i = 0; i < keyer->count; i++) {
        if(keyer->held[i] < shortest) shortest = keyer->held[i];
        if(keyer->held[i] > longest) longest = keyer->held[i];
    }
    uint32_t line = 2u * keyer->dot_ms;
    if(longest >= 2u * shortest) line = ((uint32_t)shortest + longest) / 2;
    for(uint8_t i = 0; i < keyer->count; i++) {
        keyer->symbols[i] = keyer->held[i] >= line ? '-' : '.';
    }
}

char mt_morse_key_idle(MtMorseKeyer* keyer, uint32_t idle_ms) {
    if(keyer->down) return 0;
    // The line between a symbol gap (1) and a letter gap (3) is two dots, between a letter
    // gap and a word gap (7) five.
    if(keyer->letter_open && idle_ms >= 2u * keyer->dot_ms) {
        mt_morse_settle(keyer);
        char c = keyer->count <= MT_MORSE_MAX_SYMBOLS ? mt_morse_char(keyer->symbols) : 0;
        keyer->letter_open = false;
        keyer->word_open = true;
        keyer->count = 0;
        keyer->symbols[0] = '\0';
        return c ? c : '?';
    }
    if(!keyer->letter_open && keyer->word_open && idle_ms >= 5u * keyer->dot_ms) {
        keyer->word_open = false;
        return ' ';
    }
    return 0;
}

// ---- sending

size_t mt_morse_encode(const char* text, uint16_t dot_ms, MtMorseElement* out, size_t max) {
    size_t n = 0;
    bool pending_gap = false; // a gap is owed before the next "on"
    uint8_t gap_units = 0;
    for(const char* p = text; *p; p++) {
        if(*p == ' ') {
            if(pending_gap) gap_units = 7;
            continue;
        }
        const char* code = mt_morse_code(*p);
        if(!code) continue;
        for(const char* s = code; *s; s++) {
            if(pending_gap) {
                if(n >= max) return n;
                out[n].on = false;
                out[n++].ms = (uint16_t)(gap_units * dot_ms);
            }
            if(n >= max) return n;
            out[n].on = true;
            out[n++].ms = (uint16_t)((*s == '-' ? 3 : 1) * dot_ms);
            pending_gap = true;
            gap_units = 1;
        }
        gap_units = 3;
    }
    return n;
}
