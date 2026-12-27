// Morse code: a straight key's presses to text, and text to timed on/off elements.
// Timing follows PARIS: a dot is 1200 / WPM ms, a dash 3 dots, the gap inside a letter 1,
// between letters 3, between words 7. Pure C with no Flipper dependencies, so it can be
// unit-tested on a host.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MT_MORSE_MAX_SYMBOLS 8 // dots and dashes in one character, at most

// The dot length for a speed.
uint16_t mt_morse_dot_ms(uint8_t wpm);

// The dots and dashes of a character (".-" for 'a', either case), or NULL for one Morse
// has no code for.
const char* mt_morse_code(char c);
// The character for a code, or 0 for none.
char mt_morse_char(const char* code);

// ---- keying: presses in, text out

typedef struct {
    uint16_t dot_ms; // the current estimate, following the hand
    uint16_t min_dot_ms, max_dot_ms; // how far it may follow
    char symbols[MT_MORSE_MAX_SYMBOLS + 1]; // the character being keyed, as it stands
    uint16_t held[MT_MORSE_MAX_SYMBOLS]; // its presses, read again when it is done
    uint8_t count;
    bool down;
    bool letter_open; // symbols since the last letter gap
    bool word_open; // a letter since the last word gap
} MtMorseKeyer;

void mt_morse_keyer_init(MtMorseKeyer* keyer, uint8_t wpm);

// The key went down. `gap_ms` is how long it was up before.
void mt_morse_key_down(MtMorseKeyer* keyer);
// The key came up after `held_ms`: a dot or a dash is added to the character.
void mt_morse_key_up(MtMorseKeyer* keyer, uint32_t held_ms);

// The key has been up `idle_ms`, called now and then while it is. Returns what that
// finished: a character (its code's), ' ' for a word gap, '?' for a code with no
// character, or 0 for nothing yet. Each happens once.
char mt_morse_key_idle(MtMorseKeyer* keyer, uint32_t idle_ms);

// ---- sending: text in, elements out

typedef struct {
    bool on;
    uint16_t ms;
} MtMorseElement;

// The elements of text at a dot length: an "on" for each dot and dash, an "off" for each
// gap, the gaps after the last one left out. Characters Morse has no code for are left
// out. Returns how many were written (max at most).
size_t mt_morse_encode(const char* text, uint16_t dot_ms, MtMorseElement* out, size_t max);
