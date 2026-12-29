/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "sniff_names.h"
#include <stdio.h>
#include <string.h>

/* FeliCa: names and checksums of messages. Runs after the capture only. */
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("Os")
#endif

/* Length, code, and the card's 8 byte number (IDm) in all but the first command. */
#define AFTER_IDM 10U

typedef enum {
    FelicaPolling = 0x00,
    FelicaRead = 0x06, /* "without encryption" */
    FelicaWrite = 0x08,
    FelicaNfcDep = 0xD4, /* two NFC devices, not a card */
} Felica;

/* Command code and name, short enough for the title beside "Reader": 95 pixels in bold.
 * "CONT." is the container of a phone. The names are Sony's where they are known:
 * https://nullablevoidptr.github.io/nfcf-info/commands/ */
static const char felica_names[] = "\x02"
                                   "REQUEST SERV.\0"
                                   "\x04"
                                   "REQUEST RESP.\0"
                                   "\x0A"
                                   "SEARCH SERV.\0"
                                   "\x0C"
                                   "REQ. SYS. CODE\0"
                                   "\x0E"
                                   "REQ. BLOCK INFO\0"
                                   "\x10"
                                   "AUTH 1 (DES)\0"
                                   "\x12"
                                   "AUTH 2 (DES)\0"
                                   "\x14"
                                   "READ (DES)\0"
                                   "\x16"
                                   "WRITE (DES)\0"
                                   "\x1A"
                                   "REQ. CODE LIST\0"
                                   "\x1E"
                                   "BLOCK INFO EX\0"
                                   "\x20"
                                   "SET PARAM.\0"
                                   "\x22"
                                   "CONT. ISSUE INFO\0"
                                   "\x24"
                                   "GET AREA INFO\0"
                                   "\x28"
                                   "GET NODE PROP.\0"
                                   "\x2E"
                                   "GET CONT. PROP.\0"
                                   "\x32"
                                   "REQ. SERV. V2\0"
                                   "\x34"
                                   "READ (MAC)\0"
                                   "\x36"
                                   "WRITE (MAC)\0"
                                   "\x38"
                                   "SYS. STATUS\0"
                                   "\x3A"
                                   "GET PROD. INFO\0"
                                   "\x3C"
                                   "SPEC. VERSION\0"
                                   "\x3E"
                                   "RESET MODE\0"
                                   "\x40"
                                   "AUTH 1 (AES)\0"
                                   "\x42"
                                   "AUTH 2 (AES)\0"
                                   "\x44"
                                   "READ (AES)\0"
                                   "\x46"
                                   "WRITE (AES)\0"
                                   "\x4C"
                                   "UPDATE RAND. ID\0"
                                   "\x70"
                                   "GET CONT. ID\0"
                                   "\x78"
                                   "SET NODE PROP.\0"
                                   "\xA4"
                                   "ACTIVATE 2\0"
                                   "\xA6"
                                   "INACTIVATE 2\0"
                                   "\xB0"
                                   "PUSH\0"
                                   "\xB2"
                                   "PULL\0"
                                   "\xD4"
                                   "NFC-DEP\0"
                                   "\xF0"
                                   "PING\0";

/* Nothing in this protocol makes a CRC unreadable. */
unsigned sniff_log_login_step(const SniffLog* log, size_t index, const SniffLogView* f) {
    (void)log;
    (void)index;
    (void)f;
    return 0;
}

/* First block of a read or write, and how many. */
static const char* felica_blocks(const SniffLogView* f, unsigned* number) {
    const bool write = f->data[1] == FelicaWrite;
    const size_t end = f->size - 2U;
    /* Number of services, 2 bytes for each, number of blocks, 2 or 3 bytes for each. */
    const size_t at = f->size > AFTER_IDM ? AFTER_IDM + 1U + 2U * f->data[AFTER_IDM] : end;
    if(at + 2U >= end) return write ? "WRITE" : "READ";
    *number = f->data[at + 2U];
    if(!(f->data[at + 1U] & 0x80U) && at + 3U < end) *number |= f->data[at + 3U] << 8;
    if(f->data[at] == 1U) return write ? "WRITE BLOCK #" : "READ BLOCK #";
    return write ? "WRITE BLKS #" : "READ BLOCKS #";
}

void sniff_log_title(
    const SniffLog* log,
    size_t index,
    const SniffLogView* f,
    char title[SNIFF_TITLE_BYTES]) {
    (void)log;
    (void)index;
    const char* name = NULL;
    unsigned number = 0;
    if(f->direction == '!') {
        name = "CAPTURE GAP";
    } else if(f->truncated || f->size < 4U) {
        name = "PARTIAL FRAME";
    } else if(f->direction == 'R') {
        const uint8_t command = f->data[1];
        if(command == FelicaPolling) {
            name = "POLLING $"; /* for this system */
            number = f->data[2] << 8 | f->data[3];
        } else if(command == FelicaRead || command == FelicaWrite) {
            name = felica_blocks(f, &number);
        } else {
            for(const char* p = felica_names; *p && !name; p += 2U + strlen(p + 1))
                if((uint8_t)p[0] == command) name = p + 1;
            if(!name) {
                name = "COMMAND $";
                number = command;
            }
        }
    } else {
        const uint8_t asked = f->data[1] - 1U;
        const bool status = asked == FelicaRead || asked == FelicaWrite;
        name = "REPLY, # bytes";
        number = f->size;
        if(asked == FelicaPolling) {
            name = "IDm";
        } else if(status && f->size >= AFTER_IDM + 4U) {
            if(f->data[AFTER_IDM]) {
                name = "ERROR $";
                number = f->data[AFTER_IDM + 1U];
            } else if(asked == FelicaWrite)
                name = "OK";
        }
    }
    const size_t text = strcspn(name, "#$");
    snprintf(
        title,
        SNIFF_TITLE_BYTES,
        !name[text]                                        ? "%.*s" :
        name[text] == '#'                                  ? "%.*s%u%s" :
        f->direction == 'R' && f->data[1] == FelicaPolling ? "%.*s%04X%s" :
                                                             "%.*s%02X%s",
        (int)text,
        name,
        number,
        name[text] ? name + text + 1 : "");
}

static uint16_t felica_crc(const uint8_t* data, size_t size) {
    uint16_t crc = 0;
    while(size--) {
        crc ^= *data++ << 8;
        for(unsigned i = 0; i < 8; i++)
            crc = crc << 1 ^ (crc & 0x8000U ? 0x1021U : 0U);
    }
    return crc;
}

bool sniff_log_validate(SniffLog* log) {
    for(size_t i = 0; i < log->count; i++) {
        SniffLogView f;
        if(!sniff_log_get(log, i, &f)) return false;
        SniffIntegrity crc = SniffIntegrityNA;
        if(!f.truncated && f.size >= 3U && f.bits == f.size * 8U) {
            const size_t size = f.size - 2U;
            const uint16_t sent = f.data[size] << 8 | f.data[size + 1U];
            crc = felica_crc(f.data, size) == sent ? SniffIntegrityMatch : SniffIntegrityDiff;
        }
        sniff_log_mark(log, i, crc, SniffIntegrityNA);
    }
    return true;
}
