/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "sniff_names.h"
#include <stdio.h>
#include <string.h>

/* ISO 14443B: names and checksums of messages. Runs after the capture only. */
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("Os")
#endif

typedef enum {
    Iso14443bRequest = 0x05, /* its lower half alone, with a slot number above: slot marker */
    Iso14443bInitiate = 0x06, /* ST SRI, SRT and ST25TB cards, as the next three */
    Iso14443bSelect = 0x0E,
    Iso14443bGetUid = 0x0B,
    Iso14443bAttrib = 0x1D,
    Iso14443bHalt = 0x50,
} Iso14443b;

/* Entries: kind, command, frame size with CRC (0 = any), name. '#' in a name is the byte
 * after the command. Kinds: r = reader command, a = ISO 7816 APDU by INS. Short enough for
 * the title beside "Reader": 95 pixels in bold. */
static const char iso14443b_names[] = "r\x50\x07"
                                      "HALT\0"
                                      "r\x0E\x04"
                                      "SELECT CHIP #\0"
                                      "r\x08\x04"
                                      "READ BLOCK #\0"
                                      "r\x09\x08"
                                      "WRITE BLK #\0"
                                      "r\x0B\x03"
                                      "GET UID\0"
                                      "r\x0C\x03"
                                      "RESET\0"
                                      "r\x0F\x03"
                                      "COMPLETION\0"
                                      "a\xA4\x00"
                                      "SELECT FILE\0"
                                      "a\xB0\x00"
                                      "READ BINARY\0"
                                      "a\xB2\x00"
                                      "READ RECORD\0"
                                      "a\xD6\x00"
                                      "UPDATE BINARY\0"
                                      "a\xCA\x00"
                                      "GET DATA\0"
                                      "a\xA8\x00"
                                      "GET PROC. OPT.\0"
                                      "a\xC0\x00"
                                      "GET RESPONSE\0"
                                      "a\x84\x00"
                                      "GET CHALLENGE\0"
                                      "a\x82\x00"
                                      "EXT. AUTH\0"
                                      "a\x88\x00"
                                      "INT. AUTH\0";

static const char* sniff_name_find(char kind, uint8_t command, size_t size) {
    for(const char* p = iso14443b_names; *p; p += 4U + strlen(p + 3)) {
        if(p[0] == kind && (uint8_t)p[1] == command && (!p[2] || (uint8_t)p[2] == size))
            return p + 3;
    }
    return NULL;
}

/* ISO 14443-4 block, by its first byte. Only for a frame long enough for a CRC. */
static const char* sniff_block_name(const SniffLogView* f) {
    if(f->size < 3U) return NULL;
    const uint8_t pcb = f->data[0];
    if((pcb & 0xE2U) == 0x02U) return "I-BLOCK";
    if(f->size > 4U) return NULL;
    if((pcb & 0xE6U) == 0xA2U) return pcb & 0x10U ? "R-BLOCK NAK" : "R-BLOCK ACK";
    if((pcb & 0xF7U) == 0xF2U) return "WAIT (WTX)";
    return (pcb & 0xF7U) == 0xC2U ? "DESELECT" : NULL;
}

/* Nothing in this protocol makes a CRC unreadable. */
unsigned sniff_log_login_step(const SniffLog* log, size_t index, const SniffLogView* f) {
    (void)log;
    (void)index;
    (void)f;
    return 0;
}

static const char* reader_name(const SniffLogView* f, unsigned* number) {
    const uint8_t command = f->data[0];
    *number = f->data[1];
    if(command == Iso14443bRequest && f->size == 5U) return f->data[2] & 8U ? "WUPB" : "REQB";
    if((command & 15U) == Iso14443bRequest && f->size == 3U) {
        *number = (command >> 4) + 1U;
        return "SLOT MARKER #";
    }
    if(command == Iso14443bInitiate && f->size == 4U && !(f->data[1] & 0xFBU))
        return f->data[1] ? "PCALL16" : "INITIATE";
    if(command == Iso14443bAttrib && f->size >= 11U) return "ATTRIB";
    const char* name = sniff_name_find('r', command, f->size);
    if(!name) name = sniff_block_name(f);
    if(!name) {
        *number = command;
        return "COMMAND $";
    }
    const size_t at = 1U + !!(command & 8U) + !!(command & 4U);
    if(name[0] == 'I' && f->size >= at + 6U && !(f->data[at] & 0x7FU)) {
        *number = f->data[at + 1U];
        name = sniff_name_find('a', f->data[at + 1U], 0);
        if(!name) name = "APDU $";
    }
    return name;
}

/* p is the command before it */
static const char* card_name(const SniffLogView* f, const SniffLogView* p, unsigned* number) {
    const uint8_t asked = p->data[0];
    if(f->size >= 14U && f->data[0] == 0x50U && (asked & 15U) == Iso14443bRequest &&
       (p->size == 5U || p->size == 3U))
        return "ATQB";
    if(f->size == 3U) {
        if(asked == Iso14443bAttrib && p->size >= 11U) return "ATTRIB OK";
        if(asked == Iso14443bHalt && p->size == 7U) return "HALT OK";
        if((asked == Iso14443bInitiate || asked == Iso14443bSelect) && p->size == 4U)
            return "CHIP ID";
    }
    if(asked == Iso14443bGetUid && p->size == 3U && f->size == 10U) return "UID";
    const char* name = f->size <= 4U && sniff_block_name(p) ? sniff_block_name(f) : NULL;
    if(name) return name;
    *number = f->size;
    return "REPLY, # bytes";
}

void sniff_log_title(
    const SniffLog* log,
    size_t index,
    const SniffLogView* f,
    char title[SNIFF_TITLE_BYTES]) {
    const char* name;
    unsigned number = 0;
    if(f->direction == '!') {
        name = "CAPTURE GAP";
    } else if(f->truncated || f->size < 3U) {
        name = "PARTIAL FRAME";
    } else if(f->direction == 'R') {
        name = reader_name(f, &number);
    } else {
        static const uint8_t none[1];
        SniffLogView p;
        if(!index || !sniff_log_get(log, index - 1U, &p) || p.direction != 'R')
            p = (SniffLogView){.data = none};
        name = card_name(f, &p, &number);
    }
    /* '#' prints the number in decimal, '$' in hex. */
    const size_t text = strcspn(name, "#$");
    snprintf(
        title,
        SNIFF_TITLE_BYTES,
        !name[text]       ? "%.*s" :
        name[text] == '#' ? "%.*s%u%s" :
                            "%.*s%02X%s",
        (int)text,
        name,
        number,
        name[text] ? name + text + 1 : "");
}

static uint16_t iso14443b_crc(const uint8_t* data, size_t size) {
    uint16_t crc = 0xFFFF;
    while(size--) {
        crc ^= *data++;
        for(unsigned i = 0; i < 8; i++)
            crc = crc >> 1 ^ (crc & 1U ? 0x8408U : 0U);
    }
    return ~crc;
}

bool sniff_log_validate(SniffLog* log) {
    for(size_t i = 0; i < log->count; i++) {
        SniffLogView f;
        if(!sniff_log_get(log, i, &f)) return false;
        SniffIntegrity crc = SniffIntegrityNA;
        if(!f.truncated && f.size >= 3U && f.bits == f.size * 8U) {
            const size_t size = f.size - 2U;
            const uint16_t sent = f.data[size] | f.data[size + 1U] << 8;
            crc = iso14443b_crc(f.data, size) == sent ? SniffIntegrityMatch : SniffIntegrityDiff;
        }
        sniff_log_mark(log, i, crc, SniffIntegrityNA);
    }
    return true;
}
