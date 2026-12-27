// SPDX-License-Identifier: GPL-3.0-only
#include "mt_rtttl.h"

#include <string.h>

static uint16_t mt_rtttl_number(const char** p) {
    uint32_t n = 0;
    while(**p >= '0' && **p <= '9') {
        n = n * 10 + (uint32_t)(**p - '0');
        if(n > 9999) n = 9999;
        (*p)++;
    }
    return (uint16_t)n;
}

static void mt_rtttl_spaces(const char** p) {
    while(**p == ' ')
        (*p)++;
}

bool mt_rtttl_begin(MtRtttl* tune, const char* text) {
    const char* settings = strchr(text, ':');
    const char* notes = settings ? strchr(settings + 1, ':') : NULL;
    if(!notes) return false;

    uint16_t bpm = 63;
    tune->duration = 4;
    tune->octave = 6;
    for(const char* p = settings + 1; p < notes;) {
        mt_rtttl_spaces(&p);
        char key = *p | 0x20;
        if(p[1] != '=') {
            p++;
            continue;
        }
        p += 2;
        uint16_t value = mt_rtttl_number(&p);
        if(key == 'd' && value >= 1 && value <= 64) tune->duration = (uint8_t)value;
        if(key == 'o' && value >= 3 && value <= 8) tune->octave = (uint8_t)value;
        if(key == 'b' && value >= 10 && value <= 900) bpm = value;
        while(p < notes && *p != ',')
            p++;
        if(p < notes) p++;
    }
    tune->whole_ms = (uint16_t)(240000u / bpm); // four beats
    tune->p = notes + 1;
    return true;
}

bool mt_rtttl_next(MtRtttl* tune, uint16_t* frequency, uint16_t* duration_ms) {
    // Octave 4, in tenths of a hertz: c c# d d# e f f# g g# a a# b.
    static const uint16_t octave4[12] = {
        2616, 2772, 2937, 3111, 3296, 3492, 3700, 3920, 4153, 4400, 4662, 4939};
    // Where the letters a..g are in that.
    static const int8_t semitone[7] = {9, 11, 0, 2, 4, 5, 7};

    const char* p = tune->p;
    mt_rtttl_spaces(&p);
    while(*p == ',') {
        p++;
        mt_rtttl_spaces(&p);
    }
    if(!*p) return false;

    uint16_t divisor = mt_rtttl_number(&p);
    if(divisor == 0) divisor = tune->duration;
    if(divisor > 64) return false;

    char letter = *p | 0x20;
    int8_t note = -1; // a pause
    if(letter >= 'a' && letter <= 'g') {
        note = semitone[letter - 'a'];
    } else if(letter != 'p') {
        return false;
    }
    p++;
    if(*p == '#' || *p == '_') {
        if(note >= 0) note++;
        p++;
    }
    bool dotted = false;
    if(*p == '.') { // the dot may come before the octave or after it
        dotted = true;
        p++;
    }
    uint8_t octave = tune->octave;
    if(*p >= '3' && *p <= '8') octave = (uint8_t)(*p++ - '0');
    if(*p == '.') {
        dotted = true;
        p++;
    }

    uint32_t ms = (uint32_t)tune->whole_ms / divisor;
    if(dotted) ms += ms / 2;
    *duration_ms = ms > 0xFFFF ? 0xFFFF : (uint16_t)ms;
    if(note < 0) {
        *frequency = 0;
    } else {
        if(note > 11) { // b#
            note -= 12;
            octave++;
        }
        uint32_t tenths = octave4[note];
        tenths = octave >= 4 ? tenths << (octave - 4) : tenths >> (4 - octave);
        *frequency = (uint16_t)((tenths + 5) / 10);
    }
    tune->p = p;
    return true;
}
