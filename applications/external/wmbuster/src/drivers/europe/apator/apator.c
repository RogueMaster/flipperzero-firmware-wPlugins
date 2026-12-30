/* Apator (Poland) — diverse portfolio: amiplus elec, ELF heat,
 * OP-041A water, Ultrimis water, Powogaz water (APT), Aquastream
 * (IMT), heat cost allocators. The 162, 172 and 08 water meters are in
 * apator_water.c, NA-1 in apator_na1.c.
 *
 * wmbusmeters refs: drivers/src/{amiplus,aptmbusna,op041a,elf,elf2,
 *   ultrimisv2,aquastream,apatoreitn,apatoreitn40}.xmq.
 */

#include "../../engine/driver.h"

#include <stdio.h>

/* amiplus — smart electricity (relabelled by NES, DEV, APT, EGM). */
static const WmbusMVT k_mvt_amiplus[] = {
    {"APA", 0x01, 0x02},
    {"APA", 0x02, 0x02},
    {"APT", 0x01, 0x02},
    {"NES", 0x03, 0x02},
    {"DEV", 0x00, 0x02},
    {"DEV", 0x01, 0x02},
    {"DEV", 0x02, 0x37},
    {"EGM", 0x01, 0x02},
    {{0}, 0, 0}};
const WmbusDriver wmbus_drv_apator_amiplus = {
    .title = "Apator amiplus elec",
    .mvt = k_mvt_amiplus,
};

/* MBUS-NA1 / NA-1 water — the (APA, 0x14, 0x07) tuple now lives in
 * `apator_na1.c` which carries the real "needs key" decoder. The
 * (APA, 0x15, 0x07) tuple stays here as an OMS-walker fallback for the
 * non-encrypted variant of the meter. */
static const WmbusMVT k_mvt_na1_oms[] = {{"APA", 0x15, 0x07}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_apator_na1_oms = {
    .title = "Apator NA-1 water",
    .mvt = k_mvt_na1_oms,
};

/* OP-041A water */
static const WmbusMVT k_mvt_op041a[] = {{"APA", 0x1A, 0x07}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_apator_op041a = {
    .title = "Apator OP-041A water",
    .mvt = k_mvt_op041a,
};

/* ELF / ELF2 heat */
static const WmbusMVT k_mvt_elf[] = {
    {"APA", 0x40, 0x04},
    {"APA", 0x42, 0x04},
    {"APA", 0x42, 0x0D},
    {"APA", 0x42, 0x0C},
    {{0}, 0, 0}};
const WmbusDriver wmbus_drv_apator_elf = {
    .title = "Apator ELF heat",
    .mvt = k_mvt_elf,
};

/* Apator HCA / E.ITN (heat-cost allocator) — 1:1 port of the
 * wmbusmeters `apatoreitn` driver (drivers/src/apatoreitn.xmq).
 *
 * CI=0xA0 mfct-specific payload, 15 bytes:
 *   b0     season_start_date_lo  (raw date = 0xA000 | lo)
 *   b1-2   pad
 *   b3-4   previous_hca      uint16 LE (storagenr 1)
 *   b5-6   esb_date_raw      uint16 LE, 0 = seal intact
 *   b7-8   current_hca       uint16 LE (storagenr 0)
 *   b9-10  current_date      packed date
 *   b11-12 temp_room_prev_avg  /256 °C (matches on-meter display)
 *   b13-14 temp_room_avg       /256 °C
 *
 * Packed date (all three date fields, year base 2000):
 *   day = raw % 32, month = (raw >> 5) % 16, year = 2000 + (raw >> 9) % 32
 *
 * Upstream accepts three wrappings of the same 15-byte frame:
 * bare, 0xA0-prefixed, and the CI=0xB6 form
 * <n> <n bytes> 0xA0 <15 bytes> with n = 0x00..0x0F. */
static uint16_t apator_hca_le16(const uint8_t* p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static void apator_hca_date(uint16_t raw, char* buf, size_t cap) {
    unsigned day = raw % 32u;
    unsigned month = (raw >> 5) % 16u;
    unsigned year = 2000u + ((raw >> 9) % 32u);
    snprintf(buf, cap, "%04u-%02u-%02u", year, month, day);
}

/* Locate the n-byte direct frame inside the APDU, or NULL. */
static const uint8_t* apator_hca_frame(const uint8_t* a, size_t len, size_t n) {
    if(len == n) return a;
    if(len == n + 1 && a[0] == 0xA0) return a + 1;
    if(len >= n + 2 && a[0] <= 0x0F && len == n + 2u + a[0] && a[1 + a[0]] == 0xA0)
        return a + 2 + a[0];
    return NULL;
}

static size_t apator_hca_fallback(const uint8_t* a, size_t len, char* o, size_t cap) {
    size_t pos = (size_t)snprintf(o, cap, "Apator HCA\n");
    pos += (size_t)snprintf(
        o + pos,
        cap - pos,
        "Bytes %u\n"
        "Status bad length\n",
        (unsigned)len);

    size_t off = 0;
    int rows = 0;
    while(off < len && rows < 3 && pos + 24 < cap) {
        size_t n = len - off;
        if(n > 6) n = 6;
        pos += (size_t)snprintf(o + pos, cap - pos, "Hex%02u ", (unsigned)off);
        for(size_t i = 0; i < n && pos + 3 < cap; i++) {
            pos += (size_t)snprintf(o + pos, cap - pos, "%02X", a[off + i]);
        }
        if(pos + 1 < cap) {
            o[pos++] = '\n';
            o[pos] = '\0';
        }
        off += n;
        rows++;
    }

    return pos;
}

static size_t decode_apator_hca(
    uint16_t m,
    uint8_t v,
    uint8_t med,
    const uint8_t* a,
    size_t len,
    char* o,
    size_t cap) {
    (void)m;
    (void)v;
    (void)med;

    const uint8_t* p = apator_hca_frame(a, len, 15);
    if(!p) return apator_hca_fallback(a, len, o, cap);

    const uint16_t previous_hca = apator_hca_le16(p + 3);
    const uint16_t esb_raw = apator_hca_le16(p + 5);
    const uint16_t current_hca = apator_hca_le16(p + 7);
    const uint16_t date_raw = apator_hca_le16(p + 9);
    const uint16_t temp_prev_raw = apator_hca_le16(p + 11);
    const uint16_t temp_avg_raw = apator_hca_le16(p + 13);
    const uint16_t season_raw = (uint16_t)0xA000 | p[0];

    char date[12], season[12], esb[12];
    apator_hca_date(date_raw, date, sizeof(date));
    apator_hca_date(season_raw, season, sizeof(season));
    if(esb_raw) apator_hca_date(esb_raw, esb, sizeof(esb));

    size_t pos = (size_t)snprintf(
        o,
        cap,
        "Apator HCA\n"
        "Current %u\n"
        "Previous %u\n"
        "Date %s\n"
        "Season %s\n"
        "Seal %s\n",
        current_hca,
        previous_hca,
        date,
        season,
        esb_raw ? "BROKEN" : "OK");
    if(esb_raw) pos += (size_t)snprintf(o + pos, cap - pos, "ESBDate %s\n", esb);
    pos += (size_t)snprintf(
        o + pos,
        cap - pos,
        "TempPrev %u.%03u C\n"
        "TempAvg %u.%03u C\n",
        (unsigned)(temp_prev_raw >> 8),
        (unsigned)((temp_prev_raw & 0xFFu) * 1000u + 128u) / 256u,
        (unsigned)(temp_avg_raw >> 8),
        (unsigned)((temp_avg_raw & 0xFFu) * 1000u + 128u) / 256u);
    return pos;
}

static const WmbusMVT k_mvt_apator_hca[] = {{"APA", 0x04, 0x08}, {"APT", 0x04, 0x08}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_apator_hca = {
    .title = "Apator HCA",
    .mvt = k_mvt_apator_hca,
    .fn = &(const WmbusDriverFns){.decode = decode_apator_hca},
};

/* Apator E-ITN 40 heat cost allocator — wmbusmeters
 * drivers/src/apatoreitn40.xmq. Mfct-specific payload of 27 uint16 LE
 * words, wrapped like the E.ITN frame above:
 *   w1       season start date (packed, year bits 0)
 *   w2, w3   radiator and room temperature, int16 /16 °C
 *   w4       current month units
 *   w5..w19  units of the 1..15 months before it
 *   w20..w23 units: this billing period, previous, 2 and 3 ago
 *   w24      meter date: day bits 0-4, month 5-8, year-2000 9-15
 *   w26      seal: 0 intact, 0xFFFF broken (other bits unconfirmed)
 * Versions 09 / 0D are clear. 0A / 0E are the AES firmware, whose
 * encryption upstream neither documents nor has a telegram of: no
 * readings. */
static void apator_eitn40_temp(const uint8_t* p, char* buf, size_t cap) {
    int raw = (int16_t)apator_hca_le16(p);
    unsigned c = ((unsigned)(raw < 0 ? -raw : raw) * 100u + 8u) / 16u;
    snprintf(buf, cap, "%s%u.%02u C", raw < 0 ? "-" : "", c / 100u, c % 100u);
}

static size_t decode_apator_eitn40(const WmbusDecodeCtx* ctx, char* o, size_t cap) {
    const bool encrypted = ctx->version == 0x0A || ctx->version == 0x0E;
    const uint8_t* p = NULL;
    /* CI 0 is a caller without a frame. */
    if(!encrypted && (ctx->ci == 0 || ctx->ci == 0xA0 || ctx->ci == 0xB6))
        p = apator_hca_frame(ctx->apdu, ctx->apdu_len, 54);

#define W(i) apator_hca_le16(p + 2 * (i))
    /* A date that cannot be one means this is not the layout above. */
    unsigned date = p ? W(24) : 0;
    if((date & 31u) == 0 || ((date >> 5) & 15u) - 1u >= 12u) {
        return (size_t)snprintf(
            o,
            cap,
            "Apator E-ITN 40\nBytes  %u\nStatus  no decoder\n%s",
            (unsigned)ctx->apdu_len,
            encrypted ? "Firmware  encrypted\n" : "");
    }

    char rad[12], room[12];
    apator_eitn40_temp(p + 4, rad, sizeof(rad));
    apator_eitn40_temp(p + 6, room, sizeof(room));

    /* History comes last: a short buffer cuts the oldest months first. */
    size_t pos = (size_t)snprintf(
        o,
        cap,
        "Apator E-ITN 40\n"
        "Current %u\n"
        "Previous %u\n"
        "Date %04u-%02u-%02u\n",
        W(20),
        W(21),
        2000u + (date >> 9),
        (date >> 5) & 15u,
        date & 31u);
    const unsigned seal = W(26);
    if(pos < cap) {
        if(seal == 0 || seal == 0xFFFF)
            pos += (size_t)snprintf(o + pos, cap - pos, "Seal %s\n", seal ? "BROKEN" : "OK");
        else
            pos += (size_t)snprintf(o + pos, cap - pos, "Status 0x%04X\n", seal);
    }
    if(pos < cap)
        pos += (size_t)snprintf(
            o + pos,
            cap - pos,
            "Month %u\nRad %s\nRoom %s\n2-3yAgo %u/%u\n",
            W(4),
            rad,
            room,
            W(22),
            W(23));
    const unsigned day = W(1) & 31u, month = (W(1) >> 5) & 15u;
    if(pos < cap && day && month - 1u < 12u)
        pos += (size_t)snprintf(o + pos, cap - pos, "Season %02u-%02u\n", month, day);
    for(unsigned i = 0; i < 15 && pos < cap; i += 3)
        pos += (size_t)snprintf(
            o + pos, cap - pos, "M%u-%u %u/%u/%u\n", i + 1, i + 3, W(5 + i), W(6 + i), W(7 + i));
#undef W
    return pos < cap ? pos : cap - 1;
}

static const WmbusMVT k_mvt_apator_eitn40[] = {
    {"APA", 0x09, 0x08},
    {"APA", 0x0A, 0x08},
    {"APA", 0x0D, 0x08},
    {"APA", 0x0E, 0x08},
    {"APT", 0x09, 0x08},
    {"APT", 0x0A, 0x08},
    {"APT", 0x0D, 0x08},
    {"APT", 0x0E, 0x08},
    {{0}, 0, 0}};
const WmbusDriver wmbus_drv_apator_eitn40 = {
    .title = "Apator E-ITN 40",
    .mvt = k_mvt_apator_eitn40,
    .fn = &(const WmbusDriverFns){.decode_ex = decode_apator_eitn40},
};

/* Ultrimis water (cold), wmbusmeters ultrimisv2.xmq */
static const WmbusMVT k_mvt_ultrimis[] = {{"APA", 0x01, 0x16}, {"APA", 0x20, 0x16}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_apator_ultrimis = {
    .title = "Apator Ultrimis water",
    .mvt = k_mvt_ultrimis,
};

/* Apator Powogaz / Aquastream (IMT) */
static const WmbusMVT k_mvt_aquastream[] = {{"IMT", 0x01, 0x07}, {"IMT", 0x10, 0x07}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_apator_aquastream = {
    .title = "Apator Aquastream",
    .mvt = k_mvt_aquastream,
};
