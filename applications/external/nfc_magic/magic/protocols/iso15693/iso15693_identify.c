#include "iso15693_identify.h"

#include <furi.h>
#include <nfc/nfc_poller.h>

#define TAG "Iso15693Identify"

// A frame or its answer gets lost now and then, as often as one in five on a card that lies badly. That
// looks like a card that doesn't answer, so silence counts only after this many tries.
#define ISO15693_IDENTIFY_ATTEMPTS (8U)
#define ISO15693_IDENTIFY_RETRY_MS (5U)
#define ISO15693_IDENTIFY_FDT_FC   (20000U) // 1.5 ms, what the answers below were measured with

// Of a gen3 card, as in Proxmark3. Once its UID is locked for good both read as zeros.
#define ISO15693_IDENTIFY_GEN3_BLOCK (0x14U) // and the next one

// The first block of a gen1 card's UID. It never reads there, so where it does it is memory.
#define ISO15693_IDENTIFY_GEN1_UID_BLOCK (0x38U)

#define ISO15693_IDENTIFY_CMD_CUSTOM  (0xE0U)
#define ISO15693_IDENTIFY_MAKER_NXP   (0x04U)
#define ISO15693_IDENTIFY_MAKER_TI    (0x07U)
#define ISO15693_IDENTIFY_MAKER_OTHER (0x08U) // Fujitsu

void iso15693_identify_append_uid(BitBuffer* tx, const uint8_t* uid) {
    for(uint8_t i = ISO15693_3_UID_SIZE; i > 0; i--) {
        bit_buffer_append_byte(tx, uid[i - 1]);
    }
}

// Sends what is in tx until something comes back. A refusal is an answer too.
static bool iso15693_identify_exchange(const Iso15693Link* link) {
    for(uint32_t attempt = 0; attempt < ISO15693_IDENTIFY_ATTEMPTS; attempt++) {
        if(attempt) furi_delay_ms(ISO15693_IDENTIFY_RETRY_MS);
        if(iso15693_3_poller_send_frame(
               link->poller, link->tx, link->rx, ISO15693_IDENTIFY_FDT_FC) ==
               Iso15693_3ErrorNone &&
           bit_buffer_get_size_bytes(link->rx) > 0) {
            return true;
        }
    }
    return false;
}

static bool iso15693_identify_is_present(const Iso15693Link* link, const uint8_t* uid) {
    for(uint32_t attempt = 0; attempt < ISO15693_IDENTIFY_ATTEMPTS; attempt++) {
        if(attempt) furi_delay_ms(ISO15693_IDENTIFY_RETRY_MS);
        uint8_t now[ISO15693_3_UID_SIZE];
        if(iso15693_3_poller_inventory(link->poller, now) == Iso15693_3ErrorNone) {
            return memcmp(now, uid, ISO15693_3_UID_SIZE) == 0;
        }
    }
    return false;
}

uint8_t iso15693_identify_read_block(
    Iso15693Link* link,
    const uint8_t* uid,
    uint8_t block,
    uint8_t* data) {
    if(link->is_lost) return 0;
    bit_buffer_reset(link->tx);
    bit_buffer_append_byte(
        link->tx,
        ISO15693_3_REQ_FLAG_SUBCARRIER_1 | ISO15693_3_REQ_FLAG_DATA_RATE_HI |
            ISO15693_3_REQ_FLAG_T4_ADDRESSED);
    bit_buffer_append_byte(link->tx, ISO15693_3_CMD_READ_BLOCK);
    iso15693_identify_append_uid(link->tx, uid);
    bit_buffer_append_byte(link->tx, block);
    // Most cards refuse a block that they don't have. Silence can also be a card that was just moved, and
    // is back a moment later, so it has to be there before and after a second round of it.
    if(!iso15693_identify_exchange(link)) {
        link->is_lost = !iso15693_identify_is_present(link, uid);
        if(link->is_lost) return 0;
        if(!iso15693_identify_exchange(link)) {
            link->is_lost = !iso15693_identify_is_present(link, uid);
            return 0;
        }
    }

    const size_t size = bit_buffer_get_size_bytes(link->rx) - 1;
    if((bit_buffer_get_byte(link->rx, 0) & ISO15693_3_RESP_FLAG_ERROR) ||
       size > ISO15693_IDENTIFY_BLOCK_MAX) {
        return 0;
    }
    memcpy(data, bit_buffer_get_data(link->rx) + 1, size);
    return (uint8_t)size;
}

bool iso15693_identify_read_system_info(Iso15693_3Poller* poller, Iso15693_3SystemInfo* info) {
    for(uint32_t attempt = 0; attempt < ISO15693_IDENTIFY_ATTEMPTS; attempt++) {
        if(attempt) furi_delay_ms(ISO15693_IDENTIFY_RETRY_MS);
        memset(info, 0, sizeof(*info));
        if(iso15693_3_poller_get_system_info(poller, info) == Iso15693_3ErrorNone) return true;
    }
    memset(info, 0, sizeof(*info));
    return false;
}

bool iso15693_identify_is_gen3(Iso15693Link* link, const uint8_t* uid) {
    static const uint8_t signature[][4] = {{0xA5, 0x2B, 0x44, 0x2C}, {0x21, 0xAE, 0x93, 0x00}};
    // One of the two is enough: to refuse a card too many costs less than to destroy one
    for(uint8_t i = 0; i < COUNT_OF(signature); i++) {
        uint8_t data[ISO15693_IDENTIFY_BLOCK_MAX];
        if(iso15693_identify_read_block(link, uid, ISO15693_IDENTIFY_GEN3_BLOCK + i, data) ==
               sizeof(signature[i]) &&
           memcmp(data, signature[i], sizeof(signature[i])) == 0) {
            return true;
        }
    }
    return false;
}

// Does the card answer to a command of this maker that doesn't exist?
static bool iso15693_identify_knows_maker(const Iso15693Link* link, uint8_t maker) {
    const uint8_t frame[] = {
        ISO15693_3_REQ_FLAG_SUBCARRIER_1 | ISO15693_3_REQ_FLAG_DATA_RATE_HI,
        ISO15693_IDENTIFY_CMD_CUSTOM,
        maker,
        0x00,
    };
    bit_buffer_copy_bytes(link->tx, frame, sizeof(frame));
    return iso15693_identify_exchange(link);
}

// A chip answers a custom command only with its own maker's code in it and is silent to the rest. Gen2
// silicon answers for NXP and for TI, whatever its UID says, which no genuine chip has a reason to.
// Measured on one gen2 card, and not on any gen1 one. The third code is for a card that answers to all.
bool iso15693_identify_is_gen2(const Iso15693Link* link) {
    return iso15693_identify_knows_maker(link, ISO15693_IDENTIFY_MAKER_NXP) &&
           iso15693_identify_knows_maker(link, ISO15693_IDENTIFY_MAKER_TI) &&
           !iso15693_identify_knows_maker(link, ISO15693_IDENTIFY_MAKER_OTHER);
}

static Iso15693CardType iso15693_identify_get_type(Iso15693Link* link, const uint8_t* uid) {
    if(iso15693_identify_is_gen3(link, uid)) return Iso15693CardTypeGen3;
    if(iso15693_identify_is_gen2(link)) return Iso15693CardTypeGen2;

    uint8_t data[ISO15693_IDENTIFY_BLOCK_MAX];
    return iso15693_identify_read_block(link, uid, ISO15693_IDENTIFY_GEN1_UID_BLOCK, data) ?
               Iso15693CardTypeOrdinary :
               Iso15693CardTypeUnknown;
}

typedef struct {
    uint8_t* uid;
    Iso15693CardInfo* info;
    bool is_found;
} Iso15693IdentifyContext;

static NfcCommand iso15693_identify_callback(NfcGenericEventEx event, void* context) {
    Iso15693IdentifyContext* instance = context;
    Iso15693_3Poller* poller = event.poller;

    instance->is_found =
        (iso15693_3_poller_inventory(poller, instance->uid) == Iso15693_3ErrorNone);
    if(!instance->is_found) return NfcCommandStop;

    Iso15693_3SystemInfo system_info;
    iso15693_identify_read_system_info(poller, &system_info);
    instance->info->block_count = system_info.block_count;

    Iso15693Link link = {
        .poller = poller,
        .tx = bit_buffer_alloc(ISO15693_IDENTIFY_BUFFER_SIZE),
        .rx = bit_buffer_alloc(ISO15693_IDENTIFY_BUFFER_SIZE),
    };
    instance->info->type = iso15693_identify_get_type(&link, instance->uid);
    bit_buffer_free(link.tx);
    bit_buffer_free(link.rx);
    FURI_LOG_I(TAG, "type %d, %u blocks", instance->info->type, instance->info->block_count);
    return NfcCommandStop;
}

bool iso15693_identify_scan(Nfc* nfc, uint8_t* uid, Iso15693CardInfo* info) {
    furi_assert(nfc);
    furi_assert(uid);
    furi_assert(info);

    Iso15693IdentifyContext context = {.uid = uid, .info = info};
    // The bare session, without the activation: that one reads the whole card, which the scan has no use
    // for. Its first event comes once the field is on, and the stop waits for that one to be handled.
    NfcPoller* poller = nfc_poller_alloc(nfc, NfcProtocolIso15693_3);
    nfc_poller_start_ex(poller, iso15693_identify_callback, &context);
    nfc_poller_stop(poller);
    nfc_poller_free(poller);
    return context.is_found;
}
