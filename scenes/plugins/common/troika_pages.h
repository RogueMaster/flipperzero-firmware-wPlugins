#pragma once

#include "../../../metroflip_i.h"
#include <nfc/protocols/mf_classic/mf_classic.h>

/* A part of a Troika card (Moscow) with the ticket of some means of transport: 32 bytes. The paper
 * tickets have only one of them. */
typedef struct {
    const char* title;
    const uint8_t* data; // NULL if it could not be read
} TroikaSection;

// On a MIFARE Classic card, a section starts with this block and has one more
const uint8_t* troika_get_section(const MfClassicData* data, uint8_t block);

// Add a page for each section that has a ticket, the most important one first. The overview is one
// more page before them. Returns false if there is no ticket
bool troika_add_pages(View* view, const TroikaSection* sections, size_t count, bool overview);
