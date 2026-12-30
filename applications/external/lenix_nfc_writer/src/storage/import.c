// SPDX-FileCopyrightText: 2026 LENIX Network Solutions e.U.
// SPDX-License-Identifier: GPL-3.0-only

#include "import.h"
#include <string.h>

static int nibble(char c) {
    if(c >= '0' && c <= '9') return c - '0';
    if(c >= 'A' && c <= 'F') return c - 'A' + 10;
    if(c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

static bool decode_hex(const char* value, uint8_t* bytes, size_t count) {
    for(size_t i = 0; i < count; ++i) {
        if(i && *value != ' ' && *value != '\t') return false;
        value += strspn(value, " \t");
        int high = nibble(*value++);
        if(high < 0) return false;
        int low = nibble(*value++);
        if(low < 0) return false;
        bytes[i] = (uint8_t)((high << 4) | low);
    }
    return value[strspn(value, " \t")] == '\0';
}

bool parse_dump(char* text, TagReading* output) {
    enum {
        Header,
        Version,
        Device,
        Uid,
        Format,
        Count,
        Size,
        Content,
        Security,
        FieldCount
    };
    const char* keys[FieldCount] = {
        "Filetype",
        "Version",
        "Device type",
        "UID",
        "Data format version",
        "Block Count",
        "Block Size",
        "Data Content",
        "Security Status"};
    const char* fields[FieldCount] = {0};
    while(*text) {
        char* line = text;
        text += strcspn(text, "\r\n");
        if(*text) *text++ = '\0';
        if(!*line || *line == '#') continue;
        char* value = strchr(line, ':');
        if(!value) return false;
        *value++ = '\0';
        value += strspn(value, " \t");
        for(size_t i = 0; i < FieldCount; ++i) {
            if(strcmp(line, keys[i]) != 0) continue;
            if(fields[i]) return false;
            fields[i] = value;
            break;
        }
    }
    for(size_t i = 0; i < Security; ++i) {
        if(i != Format && !fields[i]) return false;
    }
    TagReading reading = {.block_count = BlockCount, .block_size = BlockSize};
    Payload* candidate = &reading.payload;
    memset(candidate->status, 0xFF, sizeof(candidate->status));
    if(strcmp(fields[Header], "Flipper NFC device") || strcmp(fields[Version], "4") ||
       strcmp(fields[Device], "SLIX") || (fields[Format] && strcmp(fields[Format], "1")) ||
       strcmp(fields[Count], "8") || strcmp(fields[Size], "04") ||
       !decode_hex(fields[Uid], reading.uid, sizeof(reading.uid)) ||
       !matches_slix_l(reading.uid) ||
       !decode_hex(fields[Content], candidate->bytes, PayloadSize)) {
        return false;
    }
    if(fields[Security]) {
        if(!decode_hex(fields[Security], candidate->status, BlockCount)) return false;
        for(size_t i = 0; i < BlockCount; ++i) {
            if(candidate->status[i] > 1) return false;
        }
        candidate->has_status = true;
    }
    *output = reading;
    return true;
}
