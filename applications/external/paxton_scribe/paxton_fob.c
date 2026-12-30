#include "paxton_fob.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#define NUMBER_PAGE     (4)
#define GROUPS_PER_PAGE (6)
#define DIGITS          (8)
#define END_MARK        (0xF)

#define SWITCH2_GROUPS (24)
#define SWITCH2_USER   (1)
#define SWITCH2_SHADOW (2)

uint8_t paxton_fob_page_count(const PaxtonFob* fob) {
    return __builtin_popcount(fob->known);
}

/** Digit n of pages 4 to 7, or -1 when its page was not read or its parity is wrong. */
static int32_t paxton_digit(const PaxtonFob* fob, size_t n) {
    const uint8_t page = NUMBER_PAGE + n / GROUPS_PER_PAGE;
    if(!paxton_fob_knows(fob, page)) return -1;

    const uint32_t group = fob->page[page] >> (27 - 5 * (n % GROUPS_PER_PAGE)) & 0x1F;
    if(__builtin_popcount(group) % 2 == 0) return -1;
    return group & 0xF;
}

static const char* paxton_net2_shape(uint8_t code) {
    switch(code) {
    case 0x02:
        return "Net2 magstripe card";
    case 0x03:
        return "Net2 fob";
    case 0x06:
        return "Net2 card";
    default:
        return "Net2 token";
    }
}

// Eight digits and an end mark
static bool paxton_net2(const PaxtonFob* fob, PaxtonInfo* info) {
    uint32_t number = 0;
    for(size_t i = 0; i < DIGITS; i++) {
        const int32_t digit = paxton_digit(fob, i);
        if(digit < 0 || digit > 9) return false;
        number = number * 10 + digit;
    }
    if(paxton_digit(fob, DIGITS) != END_MARK) return false;

    snprintf(info->title, sizeof(info->title), "%s", paxton_net2_shape(fob->page[5] & 0xFF));
    snprintf(info->number, sizeof(info->number), "%08lu", (unsigned long)number);
    info->has_em4100 = true;
    info->em4100 = number;
    return true;
}

static const char* paxton_switch2_kind(uint8_t kind) {
    switch(kind) {
    case SWITCH2_USER:
        return "user";
    case SWITCH2_SHADOW:
        return "shadow";
    default:
        return "function";
    }
}

// Twenty-four digits: the number first, the kind of token at 21, its colour at 22 (not shown) and
// always 1 at 23
static bool paxton_switch2(const PaxtonFob* fob, PaxtonInfo* info) {
    // Where a user token keeps the other number, the one that a reader takes from an EM4100 tag
    static const uint8_t em4100_place[DIGITS] = {8, 10, 12, 14, 1, 3, 5, 7};

    uint8_t digit[SWITCH2_GROUPS];
    for(size_t i = 0; i < SWITCH2_GROUPS; i++) {
        const int32_t value = paxton_digit(fob, i);
        if(value < 0 || value > 9) return false;
        digit[i] = value;
    }
    if(digit[23] != 1) return false;

    uint32_t number = 0;
    uint32_t em4100 = 0;
    for(size_t i = 0; i < DIGITS; i++) {
        number = number * 10 + digit[i];
        em4100 = em4100 * 10 + digit[em4100_place[i]];
    }
    snprintf(info->title, sizeof(info->title), "Switch2 %s", paxton_switch2_kind(digit[21]));
    snprintf(info->number, sizeof(info->number), "%08lu", (unsigned long)number);

    // The other kinds set the system up, they do not open the door
    if(digit[21] == SWITCH2_USER) {
        info->has_em4100 = true;
        info->em4100 = em4100;
    }
    return true;
}

void paxton_fob_info(const PaxtonFob* fob, PaxtonInfo* info) {
    memset(info, 0, sizeof(*info));
    if(paxton_net2(fob, info) || paxton_switch2(fob, info)) return;
    snprintf(info->title, sizeof(info->title), "Unknown number");
}
