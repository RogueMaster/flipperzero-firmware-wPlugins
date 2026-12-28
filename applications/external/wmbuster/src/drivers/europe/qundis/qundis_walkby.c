/* Qundis walk-by block: DIF 0D, VIF FF 5F, 53 bytes of manufacturer data.
 * wmbusmeters drivers/src/{qwaterv2,qheatv2,qcaloric}.xmq; the logger of the
 * allocator and the 10 l water steps follow wmbusmeters PR #2212.
 *
 *   0  00 82 counter XX 00 XX XX 07 type   header (byte 3 is 00 for water,
 *                                          00 or 10 for heat, meaning unknown,
 *                                          issues #1033 and #2222; water also
 *                                          has byte 7 00)
 *   9  VIF of the three readings
 *  10  date the meter went into error (type G, FFFF = never)
 *  12  total (8 BCD digits)
 *  16  last set date, value at that date
 *  22  last month end, value at that date
 *  28  12 x int16, one per month, oldest first, the last one ending at the
 *      month end; 8000 = no data
 *  52  filler
 *
 * The monthly values are what the counter gained in the month: in 10 l
 * steps for water (the readings are in litres), else in the unit of the
 * VIF (for 05, 100 Wh, see issue #1434). An allocator restarts from 0 after
 * its set date, so the month after it is sent minus the value at that date.
 *
 * Any other layout, VIF or length shows nothing from the block.
 *
 * Encrypted block: byte 4 is 35 and bytes 5-52 are AES-128-CBC with the
 * meter key; decrypted, they are the layout above. The IV is that of mode 5,
 * with byte 2 as the access number and the identity of the meter: behind a
 * radio converter that is the 07 79 record, not the link header (wmbusmeters
 * src/manufacturer_specificities.cc, tryDecodeQundisWalkByAes; issues #2025
 * and #2100). */

#include "qundis_walkby.h"

#include "../../../protocol/wmbus_aes.h"
#include "../../../protocol/wmbus_app_layer.h"

#include <stdio.h>
#include <string.h>

#define BLOCK_LEN 53
#define MONTHS    12
#define NO_DATA   (-32768)

#define ENC_MARK 0x35 /* byte 4 of an encrypted block, 00 in clear */
#define ENC_AT   5
#define ENC_LEN  48
#define ENC_PAD  0x2F /* byte 52, in every public telegram */

#define B3_HEAT 0x10 /* byte 3 of some heat blocks, else 00 */

#define MEDIUM_HCA       0x08
#define MEDIUM_CONVERTER 0x37

typedef struct {
    const uint8_t* block;
    const uint8_t* identity; /* ID(4) M(2) Ver Type */
} Find;

static void find_cb(const WmbusRecord* r, void* ctx) {
    Find* f = ctx;
    if(!f->block && r->hdr_len == 3 && r->hdr[0] == 0x0D && r->hdr[1] == 0xFF &&
       r->hdr[2] == 0x5F && r->raw_len == BLOCK_LEN)
        f->block = r->raw;
    if(!f->identity && r->hdr_len == 2 && r->hdr[0] == 0x07 && r->hdr[1] == 0x79 &&
       r->raw_len == 8)
        f->identity = r->raw;
}

/* 8 BCD digits, least significant byte first; -1 if a nibble is no digit. */
static int32_t bcd8(const uint8_t* p) {
    int32_t v = 0;
    for(int i = 3; i >= 0; i--) {
        if((p[i] >> 4) > 9 || (p[i] & 0x0F) > 9) return -1;
        v = v * 100 + (p[i] >> 4) * 10 + (p[i] & 0x0F);
    }
    return v;
}

/* Months since January 2000 of a type G date that is the last day of its
 * month; -1 for anything else. */
static int month_end(const uint8_t* p) {
    static const uint8_t days[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    unsigned w = p[0] | ((unsigned)p[1] << 8);
    unsigned day = w & 0x1F, mon = (w >> 8) & 0x0F;
    unsigned yr = ((w >> 5) & 0x07) | (((w >> 12) & 0x0F) << 3);
    if(mon < 1 || mon > 12 || yr > 99) return -1;
    if(day != days[mon - 1] + (mon == 2 && yr % 4 == 0 ? 1u : 0u)) return -1;
    return (int)(yr * 12 + mon - 1);
}

/* The fixed bytes of a block in clear, with any VIF its meter type has. */
static bool header_known(const uint8_t* b) {
    if(b[0] != 0x00 || b[1] != 0x82 || b[4] != 0x00) return false;
    if(b[8] == QUNDIS_WALKBY_HCA) return b[7] == 0x07 && b[9] == 0x6E;
    if(b[8] == QUNDIS_WALKBY_WATER)
        return b[3] == 0x00 && (b[7] == 0x07 || b[7] == 0x00) && b[9] == 0x13;
    return b[8] == QUNDIS_WALKBY_HEAT && (b[3] == 0x00 || b[3] == B3_HEAT) && b[7] == 0x07 &&
           (b[9] == 0x05 || b[9] == 0x06 || b[9] == 0x0D || b[9] == 0x0E);
}

static bool layout_known(const uint8_t* b, uint8_t type) {
    /* Heat in MJ (0E): no public telegram shows the unit of the monthly
     * values. */
    return header_known(b) && b[8] == type && b[9] != 0x0E;
}

static Find find(const uint8_t* apdu, size_t len) {
    Find f = {NULL, NULL};
    wmbus_app_parse(apdu, len, find_cb, &f);
    return f;
}

/* Warm, plain, hot and cold water. */
static bool is_water(uint8_t medium) {
    return medium == 0x06 || medium == 0x07 || medium == 0x15 || medium == 0x16;
}

/* The block's own type is encrypted. The medium, behind a radio converter
 * that of the 07 79 record, rules out water; header_known() checks the type
 * after the decryption. */
static bool encrypted(const Find* f, uint8_t medium) {
    const uint8_t* b = f->block;
    if(!b || b[0] != 0x00 || b[1] != 0x82 || b[4] != ENC_MARK) return false;
    if(b[3] == 0x00 || medium == MEDIUM_HCA) return true;
    if(f->identity) medium = f->identity[7];
    return b[3] == B3_HEAT && !is_water(medium);
}

bool qundis_walkby_is_encrypted(const WmbusLinkFrame* link) {
    if(link->ci != 0x78) return false;
    Find f = find(link->apdu, link->apdu_len);
    return encrypted(&f, link->medium);
}

bool qundis_walkby_decrypt(
    const WmbusLinkFrame* link,
    const uint8_t key[16],
    uint8_t* out,
    size_t cap) {
    if(link->ci != 0x78 || link->apdu_len > cap) return false;
    Find f = find(link->apdu, link->apdu_len);
    if(!encrypted(&f, link->medium)) return false;

    WmbusCryptoIvCtx ivx = {.m_field = link->M, .access_no = f.block[2]};
    if(f.identity) {
        ivx.m_field = (uint16_t)(f.identity[4] | (f.identity[5] << 8));
        memcpy(ivx.a_field, f.identity, 4);
        memcpy(ivx.a_field + 4, f.identity + 6, 2);
    } else {
        /* The type byte of the IV only changes the low byte of the total,
         * which no check below can tell from a right one. */
        if(link->medium == MEDIUM_CONVERTER) return false;
        memcpy(ivx.a_field, link->a_raw, 6);
    }
    uint8_t iv[16];
    wmbus_aes_build_iv5(&ivx, iv);

    size_t at = (size_t)(f.block - link->apdu);
    memcpy(out, link->apdu, link->apdu_len);
    if(!wmbus_aes_cbc_decrypt(key, iv, f.block + ENC_AT, ENC_LEN, out + at + ENC_AT)) return false;
    out[at + 4] = 0x00;
    /* A wrong key gives random bytes: these four fit by chance once in 600
     * million telegrams, and readings also need their digits to be BCD. */
    return header_known(out + at) && out[at + BLOCK_LEN - 1] == ENC_PAD;
}

/* Append record `dif.. vif` with `n` data bytes. */
static size_t put(uint8_t* o, const char* head, size_t head_len, const uint8_t* d, size_t n) {
    memcpy(o, head, head_len);
    memcpy(o + head_len, d, n);
    return head_len + n;
}

/* The block's readings as the records of a standard telegram, so both kinds
 * of telegram get the same rows. At most 36 bytes. */
static size_t block_records(const uint8_t* b, uint8_t* o) {
    char vif = (char)b[9];
    size_t n = 0;
    n += put(o + n, (char[]){0x0C, vif}, 2, b + 12, 4);
    if(bcd8(b + 18) >= 0) {
        n += put(o + n, "\x42\x6C", 2, b + 16, 2);
        n += put(o + n, (char[]){0x4C, vif}, 2, b + 18, 4);
    }
    if(bcd8(b + 24) >= 0) {
        n += put(o + n, "\xC2\x08\x6C", 3, b + 22, 2);
        n += put(o + n, (char[]){(char)0xCC, 0x08, vif}, 3, b + 24, 4);
    }
    n += put(o + n, "\x32\x6C", 2, b + 10, 2);
    return n;
}

/* Append the monthly rows, newest first, as far as whole rows fit. Nothing
 * when the values do not agree with the two dated readings. */
static size_t logger_rows(const uint8_t* b, char* out, size_t cap, size_t pos) {
    bool hca = b[8] == QUNDIS_WALKBY_HCA;
    /* Litres per step for water. */
    int32_t step = b[8] == QUNDIS_WALKBY_WATER ? 10 : 1;
    int newest = month_end(b + 22);
    if(newest < 0) return pos;

    int32_t v[MONTHS];
    for(int i = 0; i < MONTHS; i++)
        v[i] = (int16_t)(b[28 + 2 * i] | ((unsigned)b[29 + 2 * i] << 8));

    int32_t at_set = bcd8(b + 18), at_end = bcd8(b + 24);
    bool set_never = b[16] == 0xFF && b[17] == 0xFF;
    int set = month_end(b + 16);
    /* An allocator with a set date inside a month: which value carries the
     * restart, and how much of it, is unknown. */
    if(hca && !set_never && set < 0) return pos;

    int reset = -1; /* index of the month after the set date */
    if(set >= 0 && at_set >= 0 && at_end >= 0) {
        int since = newest - set;
        if(since < 0 || since >= MONTHS) {
            if(hca) return pos;
        } else {
            int32_t sum = 0;
            bool whole = since > 0;
            for(int i = MONTHS - since; i < MONTHS; i++) {
                if(v[i] == NO_DATA) whole = false;
                sum += v[i];
            }
            /* The months since the set date add up to the difference of the
             * two readings, within a step each. */
            int32_t off = sum * step - (at_end - at_set);
            if(whole && (off > since * step || off < -since * step)) return pos;
            if(hca) reset = MONTHS - since;
        }
    } else if(hca && !set_never) {
        return pos;
    }
    /* The month that restarted is the oldest one: it would need the value at
     * the set date before this one, which is not sent. */
    if(hca && set >= 0 && newest == set) v[0] = NO_DATA;

    for(int i = 0; i < MONTHS; i++) {
        if(v[i] == NO_DATA) continue;
        if(i == reset) v[i] += at_set;
        /* A counter does not run backwards: such a value is not understood,
         * and for an allocator neither is the rest. */
        if(hca && v[i] < 0) return pos;
    }

    for(int i = MONTHS - 1; i >= 0; i--) {
        if(v[i] == NO_DATA || v[i] < 0) continue;
        int month = newest - (MONTHS - 1 - i);
        if(month < 0) break;
        char value[24];
        unsigned u = (unsigned)v[i];
        if(b[8] == QUNDIS_WALKBY_WATER)
            snprintf(value, sizeof(value), "%u.%02u m^3", u / 100, u % 100);
        else if(hca)
            snprintf(value, sizeof(value), "%u u", u);
        else if(b[9] == 0x05)
            snprintf(value, sizeof(value), "%u.%u kWh", u / 10, u % 10);
        else if(b[9] == 0x06)
            snprintf(value, sizeof(value), "%u kWh", u);
        else
            snprintf(value, sizeof(value), "%u kJ", u * 100);
        int n = snprintf(
            out + pos, cap - pos, "%04d-%02d  %s\n", 2000 + month / 12, month % 12 + 1, value);
        if(n < 0 || (size_t)n >= cap - pos) {
            out[pos] = 0;
            break;
        }
        pos += (size_t)n;
    }
    return pos;
}

size_t qundis_walkby_decode(
    const WmbusDecodeCtx* ctx,
    const char* title,
    uint8_t type,
    char* out,
    size_t cap) {
    if(ctx->ci != 0 && !wmbus_ci_is_oms(ctx->ci))
        return wmbus_engine_render_proprietary(ctx, out, cap);

    const uint8_t* b = find(ctx->apdu, ctx->apdu_len).block;

    /* The block's records, then the telegram's others (time, error flags).
     * Walk-by telegrams carry under 20 bytes of those. */
    uint8_t rec[96];
    if(b && layout_known(b, type) && bcd8(b + 12) >= 0) {
        size_t before = (size_t)(b - ctx->apdu) - 4; /* DIF VIF VIFE LVAR */
        size_t after = ctx->apdu_len - before - 4 - BLOCK_LEN;
        size_t n = block_records(b, rec);
        if(before + after <= sizeof(rec) - n) {
            memcpy(rec + n, ctx->apdu, before);
            n += before;
            memcpy(rec + n, b + BLOCK_LEN, after);
            n += after;
            size_t pos = wmbus_engine_render_oms(title, rec, n, out, cap);
            return pos < cap ? logger_rows(b, out, cap, pos) : pos;
        }
    }
    return wmbus_engine_render_oms(title, ctx->apdu, ctx->apdu_len, out, cap);
}
