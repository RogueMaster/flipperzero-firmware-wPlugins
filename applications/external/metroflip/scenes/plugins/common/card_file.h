#pragma once

#include <nfc/protocols/mf_desfire/mf_desfire.h>

// A file of a DESFire card, or some other piece of the data of a card
typedef struct {
    const uint8_t* data;
    size_t size;
} CardFile;

// The application ID is written as in files/desfire/cards.txt, for example 0x1420EF
bool card_has_application(const MfDesfireData* data, uint32_t application);

// The size is 0 if the card has no such file, or does not let anyone read it
CardFile card_file_get(const MfDesfireData* data, uint32_t application, uint8_t file);

// Up to 32 bits, the first one is the highest. The ones after the end of the file are 0
uint32_t card_file_get_bits(CardFile file, size_t position, uint8_t length);

/* A time in minutes since 1997, from a number of days (14 bits) and one of minutes (11 bits). The
 * European cards have it like this. 0 if there is no date */
uint32_t card_file_get_minutes(CardFile file, size_t position);
