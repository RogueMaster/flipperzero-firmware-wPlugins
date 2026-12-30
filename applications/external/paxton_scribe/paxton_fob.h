/**
 * @file paxton_fob.h
 * @brief What is stored in a Paxton fob, and the number in it. No hardware, so it also runs on a PC.
 *
 * A Net2 or Switch2 fob is a Hitag 2 tag in password mode: 8 pages of 32 bits. A digit takes five
 * bits, an odd parity bit and the value, six to a page from the top. Net2 has 8 digits and an end
 * mark from page 4 on, and its shape in the last byte of page 5. Switch2 has 24 digits in pages 4
 * to 7. The layout is the one the Proxmark3 project documents (client/src/cmdlfpaxton.c).
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define PAXTON_PAGES     (8)
#define PAXTON_ALL_PAGES (0xFFU)

// The password every Paxton reader sends, public for years. Page 1 of a fob holds the same word.
#define PAXTON_PASSWORD (0xBDF5E846UL)

#define PAXTON_NUMBER_SIZE (9) // 8 digits

typedef struct {
    uint32_t page[PAXTON_PAGES];
    uint8_t known; // one bit per page that was read, page 0 lowest
} PaxtonFob;

typedef struct {
    char title[24]; // "Net2 card", "Switch2 user"
    char number[PAXTON_NUMBER_SIZE]; // empty when the pages hold no number we know
    // What an EM4100 tag has to send to pass for this fob, on a reader that also takes EM4100
    bool has_em4100;
    uint32_t em4100;
} PaxtonInfo;

static inline bool paxton_fob_knows(const PaxtonFob* fob, uint8_t page) {
    return fob->known & (1U << page);
}

static inline void paxton_fob_set_page(PaxtonFob* fob, uint8_t page, uint32_t value) {
    fob->page[page] = value;
    fob->known |= 1U << page;
}

uint8_t paxton_fob_page_count(const PaxtonFob* fob);

void paxton_fob_info(const PaxtonFob* fob, PaxtonInfo* info);
