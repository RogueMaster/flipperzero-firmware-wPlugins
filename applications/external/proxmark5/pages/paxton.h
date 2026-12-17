// Paxton (Hitag2 password mode) decode for the Proxmark5 Flipper app.
// Decode logic ported from the Proxmark3 client (client/src/cmdlfpaxton.c),
// Copyright (C) Proxmark3 contributors, GPLv3 or later. See AUTHORS.md.
#ifndef PAXTON_H
#define PAXTON_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

// The fixed Paxton Hitag2 password (same on every Paxton token).
#define PAXTON_PWD_0 0xBD
#define PAXTON_PWD_1 0xF5
#define PAXTON_PWD_2 0xE8
#define PAXTON_PWD_3 0x46

typedef enum {
    PaxtonNone,
    PaxtonNet2,
    PaxtonSwitch2,
} PaxtonType;

typedef struct {
    PaxtonType type;
    uint32_t cn; // card number, digits 0-7
    uint32_t em; // number for the EM4102 downgrade
    uint8_t kind; // Switch2 token type: 1 = user, 2 = shadow
    uint8_t colour; // Switch2 colour: 1 = green, 2 = yellow, 4 = red
    uint8_t ff; // Net2 form factor byte (Hitag2 page 5, last byte)
} PaxtonCard;

// pages = pointer to Hitag2 block 4 onwards; len = bytes available (8 or 16).
// Returns the detected type and fills card; PaxtonNone if it is not Paxton.
PaxtonType paxton_decode(const uint8_t* pages, size_t len, PaxtonCard* card);

// True when an EM4102 downgrade ID is available (Net2, or Switch2 user tokens).
bool paxton_has_em(const PaxtonCard* card);

const char* paxton_kind_str(uint8_t kind); // Switch2 token kind
const char* paxton_colour_str(uint8_t colour); // Switch2 colour
const char* paxton_ff_str(uint8_t ff); // Net2 form factor

// Compute the EM4102 "covert downgrade" ID from the Paxton pages, using
// natmchugh's method (https://static.badcfe.org/paxton-covert): the digits are
// spread across pages 4,5,6 and the layout is selected by page 7 bit 13.
// pages47 points to Hitag2 page 4 (16 bytes: pages 4,5,6,7). Writes 5 ID bytes.
void paxton_em4102(const uint8_t* pages47, uint8_t out[5]);

#endif
