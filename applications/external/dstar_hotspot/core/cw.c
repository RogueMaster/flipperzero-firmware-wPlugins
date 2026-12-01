#include "cw.h"

#include <string.h>

static const char* const letters[26] = {".-",   "-...", "-.-.", "-..",  ".",    "..-.", "--.",
                                        "....", "..",   ".---", "-.-",  ".-..", "--",   "-.",
                                        "---",  ".--.", "--.-", ".-.",  "...",  "-",    "..-",
                                        "...-", ".--",  "-..-", "-.--", "--.."};
static const char* const digits[10] =
    {"-----", ".----", "..---", "...--", "....-", ".....", "-....", "--...", "---..", "----."};

const char* cw_code(char c) {
    if(c >= 'a' && c <= 'z') c = (char)(c - 32);
    if(c >= 'A' && c <= 'Z') return letters[c - 'A'];
    if(c >= '0' && c <= '9') return digits[c - '0'];
    if(c == '/') return "-..-.";
    if(c == '-') return "-....-";
    return NULL;
}

void cw_tx_init(CwTx* cw, const char* text, size_t len, uint8_t wpm, uint16_t tone_hz) {
    memset(cw, 0, sizeof(*cw));
    size_t k = 0;
    for(size_t i = 0; i < len && k < CW_TEXT_MAX; i++) {
        char c = text[i];
        if(c >= 'a' && c <= 'z') c = (char)(c - 32);
        if(c == ' ' || cw_code(c)) cw->text[k++] = c;
    }
    while(k && cw->text[k - 1] == ' ')
        k--; // no trailing word gaps
    cw->text[k] = 0;
    if(wpm == 0) wpm = CW_WPM;
    if(tone_hz == 0) tone_hz = CW_TONE_HZ;
    cw->dit_us = 1200000UL / wpm; // PARIS: a dit is 1.2 s / wpm
    cw->half_us = 500000UL / tone_hz;
    cw->stage = 0;
    cw->tone = false;
    cw->left_us = CW_LEAD_MS * 1000UL;
}

// Advance to the next segment (tone or steady, and its length). False when done.
static bool next_segment(CwTx* cw) {
    for(;;) {
        switch(cw->stage) {
        case 0: // lead finished: first mark (or the tail if there's nothing to send)
            cw->stage = 1;
            cw->pos = 0;
            cw->el = 0;
            while(cw->text[cw->pos] == ' ')
                cw->pos++;
            if(!cw->text[cw->pos]) {
                cw->stage = 3;
                cw->tone = false;
                cw->left_us = CW_LEAD_MS * 1000UL;
                return true;
            }
            break;
        case 1: { // a mark: dit or dah
            const char* code = cw_code(cw->text[cw->pos]);
            cw->tone = true;
            cw->left_us = code[cw->el] == '-' ? 3 * cw->dit_us : cw->dit_us;
            cw->stage = 2;
            return true;
        }
        case 2: { // the gap after a mark: element, letter or word
            const char* code = cw_code(cw->text[cw->pos]);
            cw->tone = false;
            if(code[cw->el + 1]) {
                cw->el++;
                cw->left_us = cw->dit_us;
                cw->stage = 1;
                return true;
            }
            cw->el = 0;
            cw->pos++;
            uint32_t gap = 3; // between letters
            while(cw->text[cw->pos] == ' ') {
                gap = 7; // between words
                cw->pos++;
            }
            if(!cw->text[cw->pos]) {
                cw->stage = 3; // the tail is the final gap
                cw->left_us = CW_LEAD_MS * 1000UL;
                return true;
            }
            cw->left_us = gap * cw->dit_us;
            cw->stage = 1;
            return true;
        }
        case 3:
            cw->stage = 4;
            return false;
        default:
            return false;
        }
    }
}

bool cw_tx_next_run(CwTx* cw, bool* level, uint32_t* duration_us) {
    while(cw->left_us == 0)
        if(!next_segment(cw)) return false;
    if(cw->tone) {
        uint32_t us = cw->left_us < cw->half_us ? cw->left_us : cw->half_us;
        cw->left_us -= us;
        cw->level = !cw->level;
        *level = cw->level;
        *duration_us = us;
    } else {
        *level = cw->level; // steady carrier: hold whatever level we're on
        *duration_us = cw->left_us;
        cw->left_us = 0;
    }
    return true;
}
