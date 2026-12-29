/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "sniff_names.h"
#include <stdio.h>
#include <string.h>

/* ISO 14443A: names and checksums of messages. Runs after the capture only: keep it small so
 * the capture ring can be larger. */
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("Os")
#endif

/* Entries: kind, command, frame size with CRC (0 = any), name. '#' in a name is
 * the byte after the command. Kinds: r = plain reader command, a = ISO 7816 APDU
 * by INS, d = DESFire command. */
static const char iso14443a_names[] = "r\x30\x04"
                                      "READ #\0"
                                      "r\x3A\x05"
                                      "FAST READ #\0"
                                      "r\xA2\x08"
                                      "WRITE #\0"
                                      "r\xA0\x04"
                                      "WRITE #\0"
                                      "r\x60\x03"
                                      "GET VERSION\0"
                                      "r\x60\x04"
                                      "AUTH A #\0"
                                      "r\x61\x04"
                                      "AUTH B #\0"
                                      "r\x50\x04"
                                      "HALT\0"
                                      "r\xE0\x04"
                                      "RATS\0"
                                      "r\xD0\x05"
                                      "PPS\0"
                                      "r\xC2\x03"
                                      "DESELECT\0"
                                      "r\x1A\x04"
                                      "3DES AUTH\0"
                                      "r\xAF\x13"
                                      "3DES AUTH 2\0"
                                      "r\x1B\x07"
                                      "PWD AUTH\0"
                                      "r\x39\x04"
                                      "READ CNT #\0"
                                      "r\x3C\x04"
                                      "READ SIG\0"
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
                                      "d\x5A\x00"
                                      "SELECT APP\0"
                                      "d\x6A\x00"
                                      "GET APP IDS\0"
                                      "d\x6F\x00"
                                      "GET FILE IDS\0"
                                      "d\xF5\x00"
                                      "FILE SETTINGS\0"
                                      "d\xBD\x00"
                                      "READ DATA\0"
                                      "d\xAD\x00"
                                      "READ DATA\0"
                                      "d\x60\x00"
                                      "GET VERSION\0"
                                      "d\xAF\x00"
                                      "MORE DATA\0"
                                      "d\x0A\x00"
                                      "AUTH DES\0"
                                      "d\x1A\x00"
                                      "AUTH 3DES\0"
                                      "d\xAA\x00"
                                      "AUTH AES\0"
                                      "d\x71\x00"
                                      "AUTH EV2\0";

static const char* sniff_name_find(char kind, uint8_t command, size_t size) {
    for(const char* p = iso14443a_names; *p; p += 4U + strlen(p + 3)) {
        if(p[0] == kind && (uint8_t)p[1] == command && (!p[2] || (uint8_t)p[2] == size))
            return p + 3;
    }
    return NULL;
}

static bool sniff_is_select(const SniffLogView* f) {
    return f->size >= 2 && (f->data[0] == 0x93 || f->data[0] == 0x95 || f->data[0] == 0x97);
}

/* ISO 14443-4 block, by its first byte. Only for a frame long enough for a CRC. */
static const char* sniff_block_name(const SniffLogView* f) {
    if(f->size < 3) return NULL;
    const uint8_t pcb = f->data[0];
    if((pcb & 0xE2U) == 0x02U) return "I-BLOCK";
    if(f->size > 4) return NULL;
    if((pcb & 0xE6U) == 0xA2U) return pcb & 0x10U ? "R-BLOCK NAK" : "R-BLOCK ACK";
    if((pcb & 0xF7U) == 0xF2U) return "WAIT (WTX)";
    return (pcb & 0xF7U) == 0xC2U ? "DESELECT" : NULL;
}

unsigned sniff_log_login_step(const SniffLog* log, size_t index, const SniffLogView* f) {
    /* A plain 7-bit request or a valid CRC cannot be inside a login, and a
     * card that answers AUTH with 4 bits refused it. */
    if(f->crc == SniffIntegrityMatch || f->bits == 7 || f->direction == '!') return 0;
    for(size_t i = index; i-- > 0;) {
        SniffLogView p;
        if(!sniff_log_get(log, i, &p) || p.bits == 7 || p.direction == '!') return 0;
        if(p.crc != SniffIntegrityMatch) continue;
        if(p.direction != 'R' || p.size != 4 || (p.data[0] & 0xFEU) != 0x60U) return 0;
        const size_t step = index - i;
        if(step == 1 && f->bits == 4) return 0;
        return step < 4 ? step : 4;
    }
    return 0;
}

/* A card answers a command once. An unfinished fragment between a complete command
 * and its complete, correct reply is not that answer, so most likely noise. It could
 * still be a damaged repeat of the command: not labelled if it starts like it. */
static bool sniff_is_noise(const SniffLog* log, size_t index, const SniffLogView* f) {
    SniffLogView p;
    size_t at = index;
    do {
        if(!sniff_log_get(log, ++at, &p)) return false;
    } while(p.truncated);
    if(p.direction != 'C' || (p.crc != SniffIntegrityMatch && p.bcc != SniffIntegrityMatch))
        return false;
    at = index;
    do {
        if(!at || !sniff_log_get(log, --at, &p)) return false;
    } while(p.truncated);
    return p.direction == 'R' && p.crc != SniffIntegrityDiff &&
           (f->direction == 'C' || memcmp(f->data, p.data, f->size > 1 && p.size > 1 ? 2 : 1));
}

void sniff_log_title(
    const SniffLog* log,
    size_t index,
    const SniffLogView* f,
    char title[SNIFF_TITLE_BYTES]) {
    static const char* const login[] = {"AUTH: nt", "AUTH: nr ar", "AUTH: at", "ENCRYPTED"};
    const char* name = NULL;
    unsigned number = 0;
    SniffLogView p = {0};
    const unsigned step = sniff_log_login_step(log, index, f);
    if(f->direction == '!') {
        name = "CAPTURE GAP";
    } else if(f->truncated) {
        name = sniff_is_noise(log, index, f) ? "NOISE?" : "PARTIAL FRAME";
    } else if(step) {
        name = login[step - 1];
    } else if(f->direction == 'R') {
        number = f->data[f->size > 1];
        if(f->bits == 7) {
            name = f->data[0] == 0x26 ? "REQA" : f->data[0] == 0x52 ? "WUPA" : NULL;
        } else if(sniff_is_select(f)) {
            name = f->data[1] == 0x70 ? "SELECT CL#" : "ANTICOLL CL#";
            number = (f->data[0] - 0x91U) / 2U;
        } else {
            name = sniff_name_find('r', f->data[0], f->size);
            if(!name) name = sniff_block_name(f);
            const size_t at = 1U + !!(f->data[0] & 8U) + !!(f->data[0] & 4U);
            if(name && name[0] == 'I' && f->size > at + 2U) {
                const uint8_t* d = f->data + at;
                const bool apdu = f->size >= at + 6U;
                const char* inner = NULL;
                if(apdu && !(d[0] & 0x7FU)) {
                    inner = sniff_name_find('a', d[1], 0);
                    number = d[1];
                    name = "APDU $";
                } else {
                    inner = sniff_name_find('d', apdu && d[0] == 0x90 ? d[1] : d[0], 0);
                }
                if(inner) name = inner;
            }
        }
        if(!name) {
            name = "COMMAND $";
            number = f->data[0];
        }
    } else {
        if(index) sniff_log_get(log, index - 1U, &p);
        if(p.direction != 'R') p.size = p.bits = 0;
        if(f->bcc != SniffIntegrityNA)
            name = "UID";
        else if(f->bits == 4)
            name = (f->data[0] & 15U) == 10U ? "ACK" : "NAK";
        else if(p.bits == 7)
            name = "ATQA";
        else if(p.size == 9 && sniff_is_select(&p))
            name = "SAK";
        else if(p.size == 4 && p.data[0] == 0xE0)
            name = "ATS";
        else if(f->size <= 4 && f->crc == SniffIntegrityMatch && sniff_block_name(&p))
            name = sniff_block_name(f);
        if(!name) {
            name = "REPLY, # bytes";
            number = f->size;
        }
    }
    /* '#' prints the number in decimal, '$' in hex. */
    const size_t text = strcspn(name, "#$");
    if(name[text])
        snprintf(
            title,
            SNIFF_TITLE_BYTES,
            name[text] == '#' ? "%.*s%u%s" : "%.*s%02X%s",
            (int)text,
            name,
            number,
            name + text + 1);
    else
        snprintf(title, SNIFF_TITLE_BYTES, "%s", name);
}

static uint16_t iso14443a_crc(const uint8_t* data, size_t size) {
    uint16_t crc = 0x6363;
    for(size_t i = 0; i < size; i++) {
        uint8_t v = data[i] ^ (uint8_t)crc;
        v ^= (uint8_t)(v << 4);
        crc = (crc >> 8) ^ ((uint16_t)v << 8) ^ ((uint16_t)v << 3) ^ (v >> 4);
    }
    return crc;
}

bool sniff_log_validate(SniffLog* log) {
    SniffLogView f, previous = {0};
    for(size_t i = 0; i < log->count; i++) {
        if(!sniff_log_get(log, i, &f)) return false;
        SniffIntegrity crc = SniffIntegrityNA, bcc = SniffIntegrityNA;
        if(!f.truncated && f.bits == f.size * 8U) {
            if(f.direction == 'C' && f.size == 5 && previous.direction == 'R' &&
               previous.size == 2 && previous.bits == 16 &&
               (previous.data[0] == 0x93 || previous.data[0] == 0x95 ||
                previous.data[0] == 0x97) &&
               previous.data[1] == 0x20) {
                bcc = (f.data[0] ^ f.data[1] ^ f.data[2] ^ f.data[3]) == f.data[4] ?
                          SniffIntegrityMatch :
                          SniffIntegrityDiff;
            } else if(f.size >= 3) {
                const uint16_t value = iso14443a_crc(f.data, f.size - 2);
                crc = (uint8_t)value == f.data[f.size - 2] &&
                              (uint8_t)(value >> 8) == f.data[f.size - 1] ?
                          SniffIntegrityMatch :
                          SniffIntegrityDiff;
            }
        }
        sniff_log_mark(log, i, crc, bcc);
        previous = f;
    }
    return true;
}
