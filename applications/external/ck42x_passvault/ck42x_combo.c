#include "ck42x_combo.h"

#include <string.h>

static const char ck_combo_taps[CkComboButtonCount] = {'u', 'd', 'l', 'r', 'o'};
static const char ck_combo_holds[CkComboButtonCount] = {'U', 'D', 'L', 'R', 'O'};

static const uint16_t ck_combo_tones[CK_COMBO_TONE_COUNT] =
    {523, 587, 659, 784, 880, 1047, 1175, 1319, 1568, 1760, 2093, 2349};

char ck_combo_symbol(CkComboButton button, bool held) {
    if((unsigned)button >= CkComboButtonCount) return 0;
    return held ? ck_combo_holds[button] : ck_combo_taps[button];
}

bool ck_combo_push(CkCombo* combo, CkComboButton button, bool held) {
    char symbol = ck_combo_symbol(button, held);
    if(!combo || !symbol || combo->length >= CK_COMBO_MAX_LEN) return false;
    combo->moves[combo->length++] = symbol;
    combo->moves[combo->length] = '\0';
    return true;
}

bool ck_combo_pop(CkCombo* combo) {
    if(!combo || combo->length == 0) return false;
    combo->moves[--combo->length] = '\0';
    return true;
}

void ck_combo_clear(CkCombo* combo) {
    if(!combo) return;
    volatile uint8_t* p = (volatile uint8_t*)combo;
    for(size_t i = 0; i < sizeof(*combo); i++)
        p[i] = 0;
}

static bool ck_combo_is_symbol(char c) {
    for(size_t i = 0; i < CkComboButtonCount; i++) {
        if(c == ck_combo_taps[i] || c == ck_combo_holds[i]) return true;
    }
    return false;
}

bool ck_combo_string_ok_for_new(const char* moves) {
    if(!moves) return false;
    size_t length = strlen(moves);
    if(length < CK_COMBO_MIN_LEN || length > CK_COMBO_MAX_LEN) return false;
    for(size_t i = 0; i < length; i++) {
        if(!ck_combo_is_symbol(moves[i])) return false;
    }
    return true;
}

uint32_t ck_combo_backoff_ms(uint32_t failures) {
    if(failures <= CK_COMBO_FREE_FAILS) return 0;
    uint32_t doublings = failures - CK_COMBO_FREE_FAILS - 1U;
    uint32_t wait = CK_COMBO_BACKOFF_BASE_MS;
    while(doublings-- && wait < CK_COMBO_BACKOFF_MAX_MS)
        wait *= 2U;
    return wait > CK_COMBO_BACKOFF_MAX_MS ? CK_COMBO_BACKOFF_MAX_MS : wait;
}

uint32_t ck_combo_tone_hz(uint8_t position) {
    if(position >= CK_COMBO_TONE_COUNT) position = CK_COMBO_TONE_COUNT - 1U;
    return ck_combo_tones[position];
}
