/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "sniff_names.h"
#include <stdio.h>
#include <string.h>

/* ISO 15693 and iCLASS: names and checksums of messages. Runs after the capture only. */
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("Os")
#endif

#define FLAG_INVENTORY 0x04U /* the request flags mean something else with it */
#define FLAG_ADDRESSED 0x20U /* the tag's UID follows the command */

/* Command byte and name. After '#' comes the number of the first block. From A0 up
 * every maker has its own commands: these are NXP's. */
static const char iso15693_names[] = "\x01"
                                     "INVENTORY\0"
                                     "\x02"
                                     "STAY QUIET\0"
                                     "\x20"
                                     "READ BLOCK #\0"
                                     "\x21"
                                     "WRITE BLOCK #\0"
                                     "\x22"
                                     "LOCK BLOCK #\0"
                                     "\x23"
                                     "READ BLOCKS #\0"
                                     "\x24"
                                     "WRITE BLKS #\0"
                                     "\x25"
                                     "SELECT\0"
                                     "\x26"
                                     "RESET TO READY\0"
                                     "\x27"
                                     "WRITE AFI\0"
                                     "\x28"
                                     "LOCK AFI\0"
                                     "\x29"
                                     "WRITE DSFID\0"
                                     "\x2A"
                                     "LOCK DSFID\0"
                                     "\x2B"
                                     "GET SYS. INFO\0"
                                     "\x2C"
                                     "GET SEC. #\0"
                                     "\xA0"
                                     "INVENTORY READ\0"
                                     "\xA1"
                                     "FAST INV. READ\0"
                                     "\xA2"
                                     "SET EAS\0"
                                     "\xA3"
                                     "RESET EAS\0"
                                     "\xA4"
                                     "LOCK EAS\0"
                                     "\xA5"
                                     "EAS ALARM\0"
                                     "\xA6"
                                     "PROTECT EAS\0"
                                     "\xA7"
                                     "WRITE EAS ID\0"
                                     "\xAB"
                                     "GET NXP INFO\0"
                                     "\xB2"
                                     "GET RANDOM\0"
                                     "\xB3"
                                     "SET PASSWORD\0"
                                     "\xB4"
                                     "WRITE PASSW.\0"
                                     "\xB5"
                                     "LOCK PASSWORD\0"
                                     "\xB6"
                                     "PROT. PAGE #\0"
                                     "\xB9"
                                     "DESTROY\0"
                                     "\xBA"
                                     "ENABLE PRIVACY\0"
                                     "\xBD"
                                     "READ SIGNATURE\0";

/* iCLASS (PicoPass). The low half of the first byte is the command. */
typedef enum {
    IclassNone = -1,
    IclassHalt = 0x0,
    IclassSelect = 0x1,
    IclassPage = 0x4,
    IclassCheck = 0x5,
    IclassRead4 = 0x6,
    IclassUpdate = 0x7,
    IclassReadCheck = 0x8,
    IclassActAll = 0xA,
    IclassRead = 0xC,
    IclassAct = 0xE,
    IclassDetect = 0xF,
} Iclass;

static uint16_t crc_run(uint16_t crc, const uint8_t* data, size_t size) {
    while(size--) {
        crc ^= *data++;
        for(unsigned i = 0; i < 8; i++)
            crc = crc >> 1 ^ (crc & 1U ? 0x8408U : 0U);
    }
    return crc;
}

/* Is the CRC at the end right? iCLASS commands leave out their first byte. */
static bool crc_right(const SniffLogView* f, bool iclass) {
    if(f->size < 3U) return false;
    const size_t skip = iclass && f->direction == 'R', size = f->size - 2U;
    const uint16_t crc = crc_run(iclass ? 0xE012U : 0xFFFFU, f->data + skip, size - skip);
    return (f->data[size] | f->data[size + 1U] << 8) == (uint16_t)(iclass ? crc : ~crc);
}

/* No flag tells the two protocols apart. An iCLASS command has a length of its own,
 * and those that carry a CRC must have a right one. */
static Iclass iclass_command(const SniffLogView* f) {
    if(f->direction != 'R' || f->truncated || crc_right(f, false)) return IclassNone;
    const Iclass command = (Iclass)(f->data[0] & 0x0FU);
    bool fits = false;
    switch(command) {
    case IclassHalt:
    case IclassActAll:
    case IclassAct:
    case IclassDetect:
        fits = f->size == 1U;
        break;
    case IclassRead: /* a single byte asks for the number used to tell cards apart */
        fits = f->size == 1U || (f->size == 4U && crc_right(f, true));
        break;
    case IclassReadCheck:
        fits = f->size == 2U;
        break;
    case IclassPage:
    case IclassRead4:
        fits = f->size == 4U && crc_right(f, true);
        break;
    case IclassSelect:
    case IclassCheck:
        fits = f->size == 9U;
        break;
    case IclassUpdate: /* block and 8 bytes, then a signature or a CRC */
        fits = f->size == 14U || (f->size == 12U && crc_right(f, true));
        break;
    default:
        break;
    }
    return fits ? command : IclassNone;
}

/* The command that the message at 'index' answers. */
static Iclass iclass_asked(const SniffLog* log, size_t index) {
    SniffLogView p;
    return index && sniff_log_get(log, index - 1U, &p) ? iclass_command(&p) : IclassNone;
}

static const char* iclass_name(Iclass command, const SniffLogView* f) {
    switch(command) {
    case IclassHalt:
        return "HALT";
    case IclassSelect:
        return "SELECT";
    case IclassPage:
        return "PAGE SELECT #";
    case IclassCheck:
        return "CHECK";
    case IclassRead4:
        return "READ 4 BLKS #";
    case IclassUpdate:
        return "UPDATE BLK #";
    case IclassReadCheck:
        return "READCHECK #";
    case IclassActAll:
        return "ACTALL";
    case IclassRead:
        return f->size == 1U ? "IDENTIFY" : "READ BLOCK #";
    case IclassAct:
        return "ACT";
    case IclassDetect:
        return "DETECT";
    default:
        return NULL;
    }
}

static const char* iso15693_name(const SniffLogView* f) {
    const uint8_t command = f->data[1];
    if(command >= 0xA0U && f->data[2] != 0x04U) return NULL; /* another maker */
    for(const char* p = iso15693_names; *p; p += 2U + strlen(p + 1))
        if((uint8_t)p[0] == command) return p + 1;
    return NULL;
}

/* Nothing in this protocol makes a CRC unreadable. */
unsigned sniff_log_login_step(const SniffLog* log, size_t index, const SniffLogView* f) {
    (void)log;
    (void)index;
    (void)f;
    return 0;
}

void sniff_log_title(
    const SniffLog* log,
    size_t index,
    const SniffLogView* f,
    char title[SNIFF_TITLE_BYTES]) {
    const char* name = NULL;
    unsigned number = 0;
    const Iclass command = iclass_command(f), asked_iclass = iclass_asked(log, index);
    if(f->direction == '!') {
        name = "CAPTURE GAP";
    } else if(command != IclassNone) {
        name = iclass_name(command, f);
        if(f->size > 1U) number = f->data[1];
    } else if(f->truncated || f->size < 3U) {
        name = "PARTIAL FRAME";
    } else if(f->direction == 'R') {
        name = iso15693_name(f);
        size_t at = f->data[1] >= 0xA0U ? 3U : 2U;
        if((f->data[0] & (FLAG_INVENTORY | FLAG_ADDRESSED)) == FLAG_ADDRESSED) at += 8U;
        if(at < f->size) number = f->data[at];
        if(!name) {
            name = "COMMAND $";
            number = f->data[1];
        }
    } else if(asked_iclass != IclassNone) {
        name = asked_iclass == IclassSelect && f->size == 10U ? "CSN" :
               asked_iclass == IclassCheck && f->size == 4U   ? "CARD ANSWER" :
                                                                "REPLY, # bytes";
        number = f->size;
    } else {
        SniffLogView p = {0};
        if(index) sniff_log_get(log, index - 1U, &p);
        const uint8_t asked = p.direction == 'R' && p.size > 3U ? p.data[1] : 0U;
        name = "REPLY, # bytes";
        number = f->size;
        if(f->data[0] & 1U) {
            name = "ERROR $";
            number = f->data[1];
        } else if(asked == 0x01U && f->size == 12U) {
            name = "UID";
        } else if(asked == 0x2BU) {
            name = "SYSTEM INFO";
        } else if(f->size == 3U) {
            name = "OK";
        }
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

/* These iCLASS messages have no CRC. */
static bool crc_missing(const SniffLog* log, size_t index, const SniffLogView* f) {
    const Iclass command = iclass_command(f), asked = iclass_asked(log, index);
    if(command != IclassNone)
        return command == IclassSelect || command == IclassCheck ||
               (command == IclassUpdate && f->size == 14U);
    return f->direction != 'R' && ((asked == IclassReadCheck && f->size == 8U) ||
                                   (asked == IclassCheck && f->size == 4U));
}

bool sniff_log_validate(SniffLog* log) {
    for(size_t i = 0; i < log->count; i++) {
        SniffLogView f;
        if(!sniff_log_get(log, i, &f)) return false;
        SniffIntegrity crc = SniffIntegrityNA;
        if(!f.truncated && f.size >= 3U && f.bits == f.size * 8U && !crc_missing(log, i, &f))
            crc = crc_right(&f, false) || crc_right(&f, true) ? SniffIntegrityMatch :
                                                                SniffIntegrityDiff;
        sniff_log_mark(log, i, crc, SniffIntegrityNA);
    }
    return true;
}
