// SPDX-FileCopyrightText: 2026 LENIX Network Solutions e.U.
// SPDX-License-Identifier: GPL-3.0-only

#include "payload.h"
#include <string.h>

bool matches_slix_l(const uint8_t* uid) {
    return uid[0] == 0xE0 && uid[1] == 0x04 && uid[2] == 0x03;
}

bool valid_reading(const TagReading* reading) {
    return reading && matches_slix_l(reading->uid) && reading->block_count == BlockCount &&
           reading->block_size == BlockSize;
}

char lock_mark(const Payload* payload, unsigned block) {
    if(!payload || !payload->has_status || block >= BlockCount || payload->status[block] > 1) {
        return '?';
    }
    return payload->status[block] ? 'L' : '-';
}

CompareResult compare_readings(const TagReading* file, const TagReading* tag, Comparison* result) {
    *result = (Comparison){0};
    if(!file || !tag) return CompareMissing;
    if(!valid_reading(file)) return CompareIncompatible;
    CompareResult state = compare_payload(&file->payload, tag, result);
    if(state == CompareOk) {
        result->identity = memcmp(file->uid, tag->uid, sizeof(tag->uid)) ? IdentityDifferent :
                                                                           IdentitySame;
    }
    return state;
}

CompareResult
    compare_payload(const Payload* reference, const TagReading* tag, Comparison* result) {
    *result = (Comparison){0};
    if(!reference || !tag) return CompareMissing;
    if(!valid_reading(tag)) return CompareIncompatible;
    for(unsigned i = 0; i < BlockCount; ++i) {
        unsigned offset = i * BlockSize;
        if(memcmp(reference->bytes + offset, tag->payload.bytes + offset, BlockSize)) {
            result->different[result->different_count++] = (uint8_t)i;
        }
    }
    return CompareOk;
}
