#pragma once

#include <nfc/nfc.h>
#include <lib/nfc/protocols/iso15693_3/iso15693_3_poller.h>
#include <toolbox/bit_buffer.h>

#ifdef __cplusplus
extern "C" {
#endif

// What can be told about an NfcV card without changing it: only reads, and commands that no card carries
// out. The scan names the card with it, and the poller asks again before it writes, since by then another
// card can be on the reader.

typedef enum {
    Iso15693CardTypeUnknown, // a gen1 card, a gen2 one without the sign, or an ordinary one
    Iso15693CardTypeOrdinary, // most likely: it isn't gen1, and doesn't have the sign of gen2
    Iso15693CardTypeGen2,
    Iso15693CardTypeGen3,
} Iso15693CardType;

typedef struct {
    Iso15693CardType type;
    uint16_t block_count; // 0 when the card didn't tell
} Iso15693CardInfo;

// The buffers must hold ISO15693_IDENTIFY_BUFFER_SIZE: iso15693_3_poller_send_frame copies whatever came
// into rx, and a copy that doesn't fit halts the Flipper.
typedef struct {
    Iso15693_3Poller* poller;
    BitBuffer* tx;
    BitBuffer* rx;
    bool is_lost; // the card left while a block was read. It stays set, and no other block is read.
} Iso15693Link;

#define ISO15693_IDENTIFY_BUFFER_SIZE (64U) // the SDK's own
#define ISO15693_IDENTIFY_BLOCK_MAX   (32U) // a card tells the size of a block in 5 bits

/** Looks for an NfcV card and names it. uid takes ISO15693_3_UID_SIZE bytes. False when there is none. */
bool iso15693_identify_scan(Nfc* nfc, uint8_t* uid, Iso15693CardInfo* info);

/** Reads one block of the card with this UID. data takes ISO15693_IDENTIFY_BLOCK_MAX bytes. Returns how
 *  many the block has, or 0 when it can't be read. A card that left gives 0 too, and sets is_lost. */
uint8_t iso15693_identify_read_block(
    Iso15693Link* link,
    const uint8_t* uid,
    uint8_t block,
    uint8_t* data);

/** False when the card doesn't tell. */
bool iso15693_identify_read_system_info(Iso15693_3Poller* poller, Iso15693_3SystemInfo* info);

/** Is it a gen3 card whose UID isn't locked yet? A write to the wrong block destroys one of those. With
 *  is_lost set, a false means nothing. */
bool iso15693_identify_is_gen3(Iso15693Link* link, const uint8_t* uid);

/** True for a gen2 card. Another gen2 chip may well give false. */
bool iso15693_identify_is_gen2(const Iso15693Link* link);

/** The UID goes out last byte first, the reverse of how it is printed. */
void iso15693_identify_append_uid(BitBuffer* tx, const uint8_t* uid);

#ifdef __cplusplus
}
#endif
