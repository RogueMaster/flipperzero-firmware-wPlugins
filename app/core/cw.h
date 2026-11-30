// CW identification as MCW on an FSK transmitter: during a key-down the data line
// toggles at an audio rate, so an FM receiver hears a tone; key-up holds the carrier
// steady (silence). Produces (level, microseconds) runs for the async TX engine.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define CW_WPM      20 // 47 CFR 97.119(b)(1): automatic CW ID no faster than 20 wpm
#define CW_TONE_HZ  800
#define CW_LEAD_MS  100 // steady carrier before the first element and after the last
#define CW_TEXT_MAX 16

typedef struct {
    char text[CW_TEXT_MAX + 1];
    size_t pos; // character
    size_t el; // element within it
    uint8_t stage; // 0 lead, 1 mark, 2 gap after mark, 3 tail, 4 done
    uint32_t dit_us, half_us;
    bool tone; // current segment
    uint32_t left_us; // of the current segment
    bool level;
} CwTx;

// Text is uppercased; characters without a Morse code are skipped.
void cw_tx_init(CwTx* cw, const char* text, size_t len, uint8_t wpm, uint16_t tone_hz);

// Next run; false when the identification is complete.
bool cw_tx_next_run(CwTx* cw, bool* level, uint32_t* duration_us);

// Morse for one character ('.' and '-'), or NULL.
const char* cw_code(char c);
