#include "tones.h"

#define LEAD_IN_MS  400 /* lets the walkie-talkie open its squelch */
#define LEAD_OUT_MS 100
#define MORSE_TONE  800

static bool add(ToneSequence* seq, uint16_t freq_hz, uint16_t ms) {
    if(seq->count >= TONES_SEGMENTS_MAX) return false;
    seq->segments[seq->count].freq_hz = freq_hz;
    seq->segments[seq->count].ms = ms;
    seq->count++;
    return true;
}

void tones_rewind(ToneSequence* seq) {
    seq->index = 0;
    seq->half_cycles_left = 0;
    seq->half_us = 0;
    seq->level = true;
}

void tones_build_beep(ToneSequence* seq) {
    seq->count = 0;
    add(seq, 0, LEAD_IN_MS);
    for(int i = 0; i < 4; i++) {
        add(seq, 900, 150);
        add(seq, 1300, 150);
    }
    add(seq, 0, LEAD_OUT_MS);
    tones_rewind(seq);
}

static const char* morse_for(char c) {
    static const char* const letters[26] = {
        ".-",   "-...", "-.-.", "-..",  ".",   "..-.", "--.",  "....", "..",
        ".---", "-.-",  ".-..", "--",   "-.",  "---",  ".--.", "--.-", ".-.",
        "...",  "-",    "..-",  "...-", ".--", "-..-", "-.--", "--..",
    };
    static const char* const digits[10] = {
        "-----",
        ".----",
        "..---",
        "...--",
        "....-",
        ".....",
        "-....",
        "--...",
        "---..",
        "----.",
    };
    if(c >= 'a' && c <= 'z') return letters[c - 'a'];
    if(c >= 'A' && c <= 'Z') return letters[c - 'A'];
    if(c >= '0' && c <= '9') return digits[c - '0'];
    switch(c) {
    case '.':
        return ".-.-.-";
    case ',':
        return "--..--";
    case '?':
        return "..--..";
    case '/':
        return "-..-.";
    default:
        return NULL;
    }
}

bool tones_build_morse(ToneSequence* seq, const char* text, uint8_t wpm) {
    if(wpm < 5) wpm = 5;
    const uint16_t unit = 1200 / wpm; /* standard "PARIS" timing */
    bool any = false;
    bool word_gap = false;

    seq->count = 0;
    tones_rewind(seq);
    if(!add(seq, 0, LEAD_IN_MS)) return false;

    for(; *text; text++) {
        const char* code = morse_for(*text);
        if(!code) {
            if(*text == ' ' || *text == '_') word_gap = true;
            continue;
        }
        if(any && !add(seq, 0, unit * (word_gap ? 7 : 3))) return false;
        word_gap = false;
        any = true;
        for(const char* element = code; *element; element++) {
            if(element != code && !add(seq, 0, unit)) return false;
            if(!add(seq, MORSE_TONE, *element == '-' ? unit * 3 : unit)) return false;
        }
    }
    return any && add(seq, 0, LEAD_OUT_MS);
}

uint32_t tones_duration_ms(const ToneSequence* seq) {
    uint32_t total = 0;
    for(size_t i = 0; i < seq->count; i++)
        total += seq->segments[i].ms;
    return total;
}

bool tones_next(ToneSequence* seq, bool* level, uint32_t* duration_us) {
    while(seq->half_cycles_left == 0) {
        if(seq->index >= seq->count) return false;
        const ToneSegment* segment = &seq->segments[seq->index++];
        if(segment->freq_hz == 0) {
            /* Silence: hold the carrier still on the current level. */
            *level = seq->level;
            *duration_us = (uint32_t)segment->ms * 1000;
            return true;
        }
        seq->half_us = 500000UL / segment->freq_hz;
        seq->half_cycles_left = (uint32_t)segment->ms * 1000 / seq->half_us;
    }
    seq->half_cycles_left--;
    seq->level = !seq->level;
    *level = seq->level;
    *duration_us = seq->half_us;
    return true;
}
