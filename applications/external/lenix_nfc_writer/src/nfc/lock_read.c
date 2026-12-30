// SPDX-FileCopyrightText: 2026 LENIX Network Solutions e.U.
// SPDX-License-Identifier: GPL-3.0-only

#include "lock_read.h"
#include <furi.h>
#include <string.h>
#include <toolbox/bit_buffer.h>

const char* lock_error_name(int error) {
    switch(error) {
    case Iso15693_3ErrorNone:
        return "None";
    case Iso15693_3ErrorNotPresent:
        return "NotPresent";
    case Iso15693_3ErrorBufferEmpty:
        return "BufferEmpty";
    case Iso15693_3ErrorBufferOverflow:
        return "BufferOverflow";
    case Iso15693_3ErrorFieldOff:
        return "FieldOff";
    case Iso15693_3ErrorWrongCrc:
        return "WrongCrc";
    case Iso15693_3ErrorTimeout:
        return "Timeout";
    case Iso15693_3ErrorFormat:
        return "Format";
    case Iso15693_3ErrorIgnore:
        return "Ignore";
    case Iso15693_3ErrorNotSupported:
        return "NotSupported";
    case Iso15693_3ErrorUidMismatch:
        return "UidMismatch";
    case Iso15693_3ErrorFullyHandled:
        return "FullyHandled";
    case Iso15693_3ErrorUnexpectedResponse:
        return "UnexpectedResponse";
    case Iso15693_3ErrorInternal:
        return "Internal";
    case Iso15693_3ErrorCustom:
        return "Custom";
    case Iso15693_3ErrorUnknown:
        return "Unknown";
    default:
        return "Unknown";
    }
}

// One addressed ISO15693 Read Single Block with Option. No caller-supplied command.
static Iso15693_3Error read_one(
    Iso15693_3Poller* iso,
    BitBuffer* tx,
    BitBuffer* rx,
    const uint8_t* uid,
    uint8_t block) {
    uint8_t request[2 + ISO15693_3_UID_SIZE + 1] = {
        ISO15693_3_REQ_FLAG_DATA_RATE_HI | ISO15693_3_REQ_FLAG_T4_ADDRESSED |
            ISO15693_3_REQ_FLAG_T4_OPTION,
        ISO15693_3_CMD_READ_BLOCK,
    };
    // SDK inventory uses display order. Addressed requests use least significant byte first.
    for(unsigned i = 0; i < ISO15693_3_UID_SIZE; ++i) {
        request[2 + i] = uid[ISO15693_3_UID_SIZE - 1 - i];
    }
    request[2 + ISO15693_3_UID_SIZE] = block;
    bit_buffer_copy_bytes(tx, request, sizeof(request));
    bit_buffer_reset(rx);
    return iso15693_3_poller_send_frame(iso, tx, rx, ISO15693_3_FDT_POLL_FC);
}

static bool check_block(
    Iso15693_3Poller* iso,
    BitBuffer* tx,
    BitBuffer* rx,
    TagReading* tag,
    uint8_t block,
    uint8_t* lock,
    bool strict) {
    for(unsigned attempt = 1; attempt <= (strict ? 1U : 2U); ++attempt) {
        uint32_t start = furi_get_tick();
        Iso15693_3Error error = read_one(iso, tx, rx, tag->uid, block);
        unsigned elapsed = (unsigned)(furi_get_tick() - start);
        size_t bits = bit_buffer_get_size(rx);
        FURI_LOG_D(
            "NFCW",
            "Ready ReadSingle+Option block=%u try=%u ticks=%u bits=%u sdk=Iso15693_3Error%s(%u)",
            (unsigned)block,
            attempt,
            elapsed,
            (unsigned)bits,
            lock_error_name(error),
            (unsigned)error);
        if(error != Iso15693_3ErrorNone) {
            tag->payload.status_error = (int)error;
            if(error == Iso15693_3ErrorTimeout || error == Iso15693_3ErrorWrongCrc) continue;
            return false;
        }

        // The SDK already checked and removed the CRC. Require flags, lock and four matching bytes.
        const uint8_t* reply = bit_buffer_get_data(rx);
        tag->payload.status_error = -1;
        if(bits >= 16U && (reply[0] & ISO15693_3_RESP_FLAG_ERROR)) {
            FURI_LOG_D(
                "NFCW",
                "Security rejected: tag error block=%u code=%02X",
                (unsigned)block,
                (unsigned)reply[1]);
            return false;
        }
        if(bits != (2 + BlockSize) * 8U) {
            FURI_LOG_D("NFCW", "Security rejected: length block=%u", (unsigned)block);
            return false;
        }
        if(reply[0] != 0 || reply[1] > 1) {
            FURI_LOG_D(
                "NFCW",
                "Security rejected: flags=%02X status=%02X block=%u",
                (unsigned)reply[0],
                (unsigned)reply[1],
                (unsigned)block);
            return false;
        }
        uint8_t* bytes = tag->payload.bytes + block * BlockSize;
        if(strict) {
            memcpy(bytes, reply + 2, BlockSize);
        } else if(memcmp(reply + 2, bytes, BlockSize)) {
            FURI_LOG_D("NFCW", "Security rejected: data mismatch block=%u", (unsigned)block);
            return false;
        }
        *lock = reply[1];
        return true;
    }
    return false;
}

bool read_addressed_blocks(Iso15693_3Poller* iso, BitBuffer* tx, BitBuffer* rx, TagReading* tag) {
    Payload* payload = &tag->payload;
    payload->has_status = false;
    for(uint8_t block = 0; block < BlockCount; ++block) {
        if(!check_block(iso, tx, rx, tag, block, &payload->status[block], true)) return false;
    }
    payload->status_error = 0;
    payload->has_status = true;
    return true;
}

void read_lock_bits(Iso15693_3Poller* iso, BitBuffer* tx, BitBuffer* rx, TagReading* tag) {
    Payload* payload = &tag->payload;
    payload->has_status = false;
    memset(payload->status, 0xFF, sizeof(payload->status));
    uint8_t candidate[BlockCount];
    uint32_t started = furi_get_tick();
    for(uint8_t block = 0; block < BlockCount; ++block) {
        if(!check_block(iso, tx, rx, tag, block, &candidate[block], false)) {
            FURI_LOG_D(
                "NFCW",
                "Security unknown validated=%u/8 ticks=%u",
                (unsigned)block,
                (unsigned)(furi_get_tick() - started));
            return;
        }
    }
    memcpy(payload->status, candidate, sizeof(candidate));
    payload->status_error = 0;
    payload->has_status = true;
    FURI_LOG_D("NFCW", "Security validated=8/8 ticks=%u", (unsigned)(furi_get_tick() - started));
}
