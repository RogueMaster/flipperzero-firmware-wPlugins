#pragma once

#include <bit_lib.h>
#include <nfc/protocols/mf_classic/mf_classic.h>
#include "card_fields.h"

/* The cards of the plugin "classic", which tries one after the other. Most of them have keys of
 * their own, so nothing tells them apart before the NFC app has found these keys and the data was
 * read. A new card is a ClassicCard too, in the list of classic.c. */
typedef struct {
    const char* title;
    // Add the pages of the card. Returns false, without any pages, if it is another card
    bool (*show)(View* view, const MfClassicData* data);
} ClassicCard;

extern const ClassicCard bilhete_card;
extern const ClassicCard cadiz_card;
extern const ClassicCard kazan_card;
extern const ClassicCard korona_card;
extern const ClassicCard metro_q_card;
extern const ClassicCard moscow_card;
extern const ClassicCard oyster_card;
extern const ClassicCard ricaricami_card;
extern const ClassicCard suburban_card;
extern const ClassicCard touch_n_go_card;
extern const ClassicCard umarsh_card;
extern const ClassicCard warsaw_card;

// The 16 bytes of a block, or NULL if it could not be read
const uint8_t* classic_get_block(const MfClassicData* data, uint8_t sector, uint8_t block);

// True if this is the key A or B of the sector
bool classic_has_key(const MfClassicData* data, uint8_t sector, uint64_t key);

// True if nothing was ever written to the block: only zeros, only ones, or a counter that is 0
bool classic_is_empty(const uint8_t* block);

// The same as bit_lib_get_bits_32, for cards that count the bits of a byte from the last one
uint32_t classic_get_bits_reversed(const uint8_t* block, size_t position, uint8_t length);

// The text in some bytes. Anything that can not be shown is left out
void classic_get_text(const uint8_t* bytes, size_t size, char* text);

// Add a time, unless it is an impossible one
void classic_add_time(View* view, uint8_t page, const char* label, DateTime date, bool time);

// Add a time in seconds since 1970, unless it is 0
void classic_add_seconds(View* view, uint8_t page, const char* label, uint32_t seconds, bool time);
