// Paxton (Hitag2 password mode) decode for the Proxmark5 Flipper app.
// Decode logic ported from the Proxmark3 client (client/src/cmdlfpaxton.c),
// Copyright (C) Proxmark3 contributors, GPLv3 or later. See AUTHORS.md.
#include "paxton.h"
#include <string.h>

#define PAX_BLOCK 4 // Hitag2 block size in bytes

static uint32_t pax_be32(const uint8_t* b) {
    return ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) | b[3];
}

static bool pax_odd_parity(uint8_t v) {
    uint8_t ones = 0;
    for(; v; v >>= 1) {
        ones += v & 1;
    }
    return (ones & 1);
}

// 5-bit group n of pages 4-7, six per page, the last 2 bits of a page unused.
static uint8_t pax_group(const uint8_t* pages, uint8_t n) {
    uint32_t page = pax_be32(pages + ((n / 6) * PAX_BLOCK));
    return (page >> (27 - ((n % 6) * 5))) & 0x1F;
}

// Net2: 8 digits of odd parity + BCD, then F end sentinel.
static bool pax_decode_net2(const uint8_t* pages, PaxtonCard* card) {
    uint32_t num = 0;
    for(uint8_t i = 0; i < 9; i++) {
        uint8_t g = pax_group(pages, i);
        if(pax_odd_parity(g) == false) {
            return false;
        }

        uint8_t d = g & 0xF;
        if(i == 8) {
            if(d != 0xF) {
                return false;
            }
            break;
        }

        if(d > 9) {
            return false;
        }
        num = (num * 10) + d;
    }
    card->type = PaxtonNet2;
    card->cn = num;
    card->em = num;
    card->ff = pages[7];
    return true;
}

// Switch2: 24 digits, 0-7 card number, 21 type, 22 colour, 23 always 1.
// A user token's number is digits 8,10,12,14,1,3,5,7.
static bool pax_decode_switch2(const uint8_t* pages, PaxtonCard* card) {
    uint8_t d[24];
    for(uint8_t i = 0; i < (uint8_t)(sizeof(d)); i++) {
        uint8_t g = pax_group(pages, i);
        if(pax_odd_parity(g) == false) {
            return false;
        }

        d[i] = g & 0xF;
        if(d[i] > 9) {
            return false;
        }
    }

    if(d[23] != 1) {
        return false;
    }

    for(uint8_t p = 0; p < 4; p++) {
        if(pages[(p * PAX_BLOCK) + 3] & 0x03) {
            return false;
        }
    }

    uint32_t cn = 0;
    for(uint8_t i = 0; i < 8; i++) {
        cn = (cn * 10) + d[i];
    }

    card->type = PaxtonSwitch2;
    card->cn = cn;
    card->em = cn;
    card->kind = d[21];
    card->colour = d[22];

    if(card->kind == 1) {
        static const uint8_t pos[] = {8, 10, 12, 14, 1, 3, 5, 7};
        uint32_t num = 0;
        for(uint8_t i = 0; i < (uint8_t)(sizeof(pos)); i++) {
            num = (num * 10) + d[pos[i]];
        }
        card->em = num;
    }
    return true;
}

PaxtonType paxton_decode(const uint8_t* pages, size_t len, PaxtonCard* card) {
    memset(card, 0, sizeof(PaxtonCard));

    if(len >= (2 * PAX_BLOCK) && pax_decode_net2(pages, card)) {
        return card->type;
    }

    if(len >= (4 * PAX_BLOCK) && pax_decode_switch2(pages, card)) {
        return card->type;
    }
    return PaxtonNone;
}

bool paxton_has_em(const PaxtonCard* card) {
    return card->type == PaxtonNet2 || (card->type == PaxtonSwitch2 && card->kind == 1);
}

const char* paxton_kind_str(uint8_t kind) {
    switch(kind) {
    case 1:
        return "user";
    case 2:
        return "shadow";
    default:
        return "function";
    }
}

const char* paxton_colour_str(uint8_t colour) {
    switch(colour) {
    case 1:
        return "green";
    case 2:
        return "yellow";
    case 4:
        return "red";
    default:
        return "?";
    }
}

const char* paxton_ff_str(uint8_t ff) {
    switch(ff) {
    case 0x06:
        return "iso card";
    case 0x03:
        return "fob";
    case 0x02:
        return "magstripe";
    default:
        return "unk";
    }
}

void paxton_em4102(const uint8_t* pages47, uint8_t out[5]) {
    uint32_t p4 = pax_be32(pages47);
    uint32_t p5 = pax_be32(pages47 + PAX_BLOCK);
    uint32_t p6 = pax_be32(pages47 + 2 * PAX_BLOCK);
    uint32_t p7 = pax_be32(pages47 + 3 * PAX_BLOCK);

    // Each digit is a 4-bit nibble pulled from a fixed bit offset of a page.
    // Page 7 bit 13 selects the layout (see natmchugh's converter).
    uint8_t d[8];
    if(((p7 >> 13) & 1u) == 1u) {
        // Older layout: all digits from pages 4 and 5.
        d[0] = (p4 >> 27) & 0xF;
        d[1] = (p4 >> 22) & 0xF;
        d[2] = (p4 >> 17) & 0xF;
        d[3] = (p4 >> 12) & 0xF;
        d[4] = (p4 >> 7) & 0xF;
        d[5] = (p4 >> 2) & 0xF;
        d[6] = (p5 >> 27) & 0xF;
        d[7] = (p5 >> 22) & 0xF;
    } else {
        // Covert layout: digits spread across pages 4, 5 and 6.
        d[0] = (p5 >> 17) & 0xF;
        d[1] = (p5 >> 7) & 0xF;
        d[2] = (p6 >> 27) & 0xF;
        d[3] = (p6 >> 17) & 0xF;
        d[4] = (p4 >> 22) & 0xF;
        d[5] = (p4 >> 12) & 0xF;
        d[6] = (p4 >> 2) & 0xF;
        d[7] = (p5 >> 22) & 0xF;
    }

    uint64_t em = 0;
    for(uint8_t i = 0; i < 8; i++) {
        em = (em * 10) + d[i];
    }
    out[0] = (uint8_t)((em >> 32) & 0xFF);
    out[1] = (uint8_t)((em >> 24) & 0xFF);
    out[2] = (uint8_t)((em >> 16) & 0xFF);
    out[3] = (uint8_t)((em >> 8) & 0xFF);
    out[4] = (uint8_t)(em & 0xFF);
}
