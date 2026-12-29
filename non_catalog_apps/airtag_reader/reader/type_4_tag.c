#include "ndef_tag.h"

#include <string.h>

#define TYPE_4_TAG_CC_FILE_ID   (0xE103U)
#define TYPE_4_TAG_CC_SIZE      (15U)
#define TYPE_4_TAG_TLV_NDEF     (0x04U)
#define TYPE_4_TAG_TLV_NDEF_LEN (0x06U)
#define TYPE_4_TAG_STATUS_SIZE  (2U)

// The firmware does not reassemble chained ISO-DEP responses. 59 data bytes plus the status word,
// PCB and CRC make a 64 byte frame, so the tag has no reason to split it.
#define TYPE_4_TAG_CHUNK_SIZE (59U)

typedef struct {
    Type4TagExchange exchange;
    void* context;
    uint8_t rx[TYPE_4_TAG_CHUNK_SIZE + TYPE_4_TAG_STATUS_SIZE];
    size_t rx_len; /**< Length of the response without the status word. */
} Type4Tag;

static NdefTagError type_4_tag_send(Type4Tag* tag, const uint8_t* apdu, size_t apdu_len) {
    size_t rx_len = 0;
    if(!tag->exchange(tag->context, apdu, apdu_len, tag->rx, sizeof(tag->rx), &rx_len)) {
        return NdefTagErrorLink;
    }
    if(rx_len < TYPE_4_TAG_STATUS_SIZE) return NdefTagErrorLink;

    tag->rx_len = rx_len - TYPE_4_TAG_STATUS_SIZE;
    const bool success = tag->rx[tag->rx_len] == 0x90 && tag->rx[tag->rx_len + 1] == 0x00;
    return success ? NdefTagErrorNone : NdefTagErrorNoNdef;
}

static NdefTagError type_4_tag_select_app(Type4Tag* tag) {
    static const uint8_t apdu[] = {
        0x00, 0xA4, 0x04, 0x00, 0x07, 0xD2, 0x76, 0x00, 0x00, 0x85, 0x01, 0x01, 0x00};
    return type_4_tag_send(tag, apdu, sizeof(apdu));
}

static NdefTagError type_4_tag_select_file(Type4Tag* tag, uint16_t file_id) {
    const uint8_t apdu[] = {0x00, 0xA4, 0x00, 0x0C, 0x02, file_id >> 8, file_id & 0xFF};
    return type_4_tag_send(tag, apdu, sizeof(apdu));
}

static NdefTagError
    type_4_tag_read(Type4Tag* tag, uint16_t offset, uint8_t* data, size_t len, uint8_t chunk) {
    while(len > 0) {
        const uint8_t request = len < chunk ? len : chunk;
        const uint8_t apdu[] = {0x00, 0xB0, offset >> 8, offset & 0xFF, request};

        const NdefTagError error = type_4_tag_send(tag, apdu, sizeof(apdu));
        if(error != NdefTagErrorNone) return error;
        if(tag->rx_len == 0 || tag->rx_len > request) return NdefTagErrorNoNdef;

        memcpy(data, tag->rx, tag->rx_len);
        data += tag->rx_len;
        offset += tag->rx_len;
        len -= tag->rx_len;
    }

    return NdefTagErrorNone;
}

NdefTagError type_4_tag_read_ndef(
    Type4TagExchange exchange,
    void* context,
    uint8_t* message,
    size_t* message_len) {
    Type4Tag tag = {.exchange = exchange, .context = context};

    NdefTagError error = type_4_tag_select_app(&tag);
    if(error != NdefTagErrorNone) return error;

    error = type_4_tag_select_file(&tag, TYPE_4_TAG_CC_FILE_ID);
    if(error != NdefTagErrorNone) return error;

    // Capability Container: CCLEN (2), version (1), MLe (2), MLc (2), NDEF File Control TLV (8)
    uint8_t cc[TYPE_4_TAG_CC_SIZE];
    error = type_4_tag_read(&tag, 0, cc, sizeof(cc), sizeof(cc));
    if(error != NdefTagErrorNone) return error;
    if(cc[7] != TYPE_4_TAG_TLV_NDEF || cc[8] != TYPE_4_TAG_TLV_NDEF_LEN) {
        return NdefTagErrorNoNdef;
    }

    const uint16_t max_response = (cc[3] << 8) | cc[4];
    const uint16_t ndef_file_id = (cc[9] << 8) | cc[10];
    if(max_response == 0) return NdefTagErrorNoNdef;
    const uint8_t chunk = max_response < TYPE_4_TAG_CHUNK_SIZE ? max_response :
                                                                 TYPE_4_TAG_CHUNK_SIZE;

    error = type_4_tag_select_file(&tag, ndef_file_id);
    if(error != NdefTagErrorNone) return error;

    uint8_t len_be[2];
    error = type_4_tag_read(&tag, 0, len_be, sizeof(len_be), chunk);
    if(error != NdefTagErrorNone) return error;

    const size_t len = (len_be[0] << 8) | len_be[1];
    if(len == 0 || len > NDEF_MESSAGE_MAX_SIZE) return NdefTagErrorNoNdef;

    error = type_4_tag_read(&tag, sizeof(len_be), message, len, chunk);
    if(error != NdefTagErrorNone) return error;

    *message_len = len;
    return NdefTagErrorNone;
}
