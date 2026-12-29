#include "ndef_tag.h"

#define TYPE_2_TAG_PAGE_SIZE  (4U)
#define TYPE_2_TAG_CC_ADDRESS (12U)
#define TYPE_2_TAG_CC_MAGIC   (0xE1U)
#define TYPE_2_TAG_DATA_START (16U)

// READ takes a one byte page number, memory above that needs SECTOR SELECT
#define TYPE_2_TAG_MAX_ADDRESS (256U * TYPE_2_TAG_PAGE_SIZE)

#define TYPE_2_TAG_TLV_NULL       (0x00U)
#define TYPE_2_TAG_TLV_NDEF       (0x03U)
#define TYPE_2_TAG_TLV_TERMINATOR (0xFEU)
#define TYPE_2_TAG_TLV_LONG_LEN   (0xFFU)

typedef struct {
    Type2TagRead read;
    void* context;
    uint8_t block[TYPE_2_TAG_READ_SIZE];
    size_t block_address;
    bool block_valid;
    size_t address; /**< Address of the next byte to return. */
    size_t end; /**< Address just after the data area. */
} Type2Tag;

static NdefTagError type_2_tag_next_byte(Type2Tag* tag, uint8_t* byte) {
    if(tag->address >= tag->end) return NdefTagErrorNoNdef;

    const size_t block_address = tag->address - tag->address % TYPE_2_TAG_READ_SIZE;
    if(!tag->block_valid || tag->block_address != block_address) {
        if(!tag->read(tag->context, block_address / TYPE_2_TAG_PAGE_SIZE, tag->block)) {
            tag->block_valid = false;
            return NdefTagErrorLink;
        }
        tag->block_address = block_address;
        tag->block_valid = true;
    }

    *byte = tag->block[tag->address - block_address];
    tag->address++;
    return NdefTagErrorNone;
}

static NdefTagError type_2_tag_next_length(Type2Tag* tag, size_t* length) {
    uint8_t byte = 0;
    NdefTagError error = type_2_tag_next_byte(tag, &byte);
    *length = byte;
    if(error != NdefTagErrorNone || byte != TYPE_2_TAG_TLV_LONG_LEN) return error;

    *length = 0;
    for(size_t i = 0; i < 2 && error == NdefTagErrorNone; i++) {
        error = type_2_tag_next_byte(tag, &byte);
        *length = (*length << 8) | byte;
    }
    return error;
}

NdefTagError
    type_2_tag_read_ndef(Type2TagRead read, void* context, uint8_t* message, size_t* message_len) {
    Type2Tag tag = {
        .read = read,
        .context = context,
        .address = TYPE_2_TAG_CC_ADDRESS,
        .end = TYPE_2_TAG_DATA_START,
    };

    // Capability Container: magic, version, data area size in 8 byte units, access rights
    uint8_t cc[4];
    for(size_t i = 0; i < sizeof(cc); i++) {
        const NdefTagError error = type_2_tag_next_byte(&tag, &cc[i]);
        if(error != NdefTagErrorNone) return error;
    }
    if(cc[0] != TYPE_2_TAG_CC_MAGIC) return NdefTagErrorNoNdef;

    tag.end = TYPE_2_TAG_DATA_START + cc[2] * 8U;
    if(tag.end > TYPE_2_TAG_MAX_ADDRESS) tag.end = TYPE_2_TAG_MAX_ADDRESS;

    while(true) {
        uint8_t type = 0;
        NdefTagError error = type_2_tag_next_byte(&tag, &type);
        if(error != NdefTagErrorNone) return error;
        if(type == TYPE_2_TAG_TLV_NULL) continue;
        if(type == TYPE_2_TAG_TLV_TERMINATOR) return NdefTagErrorNoNdef;

        size_t len = 0;
        error = type_2_tag_next_length(&tag, &len);
        if(error != NdefTagErrorNone) return error;

        if(type != TYPE_2_TAG_TLV_NDEF) {
            tag.address += len;
            continue;
        }

        if(len == 0 || len > NDEF_MESSAGE_MAX_SIZE) return NdefTagErrorNoNdef;
        for(size_t i = 0; i < len; i++) {
            error = type_2_tag_next_byte(&tag, &message[i]);
            if(error != NdefTagErrorNone) return error;
        }
        *message_len = len;
        return NdefTagErrorNone;
    }
}
