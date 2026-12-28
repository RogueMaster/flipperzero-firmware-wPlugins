/* BMeters Hydroclima heat cost allocator, version 0x34 — port of wmbusmeters
 * `drivers/src/hydroclimav34.xmq`.
 *
 * Unlike the versions engelmann/hydroclima.c reads, the whole payload after
 * CI 0x78 is a manufacturer block:
 *
 *     [0]     0x0F
 *     [1]     seed (low byte of the telegram counter)
 *     [2]     frame type: 0x13 / 0x12 long, 0x17 short (monthly history)
 *     [9]     U, tU, C, tC: 16-bit LE words, obfuscated
 *     [33]    (type 0x12: [31]) a word whose plain value is always 0x0800
 *
 *     sent = ((((plain + A) ^ K[seed & 15]) + 0x02D3) ^ 0x7ADE) + D
 *
 * A comes from the address bytes; D differs per meter and follows from the
 * 0x0800 word. A short frame has no such word, so it gives no values. */

#include "../../engine/driver.h"

#include <stdio.h>
#include <stdint.h>

static uint16_t le16(const uint8_t* p) {
    return (uint16_t)(p[0] | (p[1] << 8));
}

static uint16_t obfuscate(uint16_t plain, uint16_t a, uint16_t k) {
    return (uint16_t)((uint16_t)((uint16_t)(plain + a) ^ k) + 0x02D3) ^ 0x7ADE;
}

static uint16_t reveal(uint16_t sent, uint16_t a, uint16_t k, uint16_t d) {
    uint16_t x = (uint16_t)(sent - d) ^ 0x7ADE;
    return (uint16_t)((uint16_t)((uint16_t)(x - 0x02D3) ^ k) - a);
}

static size_t decode_v34(const WmbusDecodeCtx* ctx, char* o, size_t cap) {
    static const uint16_t k_key[16] = {
        2641,
        2591,
        28160,
        5283,
        39804,
        56424,
        5228,
        65303,
        10694,
        39854,
        56477,
        14183,
        57667,
        57823,
        28745,
        19734,
    };
    static const char k_title[] = "BMeters Hydroclima\n";
    const uint8_t* m = ctx->apdu;
    const uint8_t* id = ctx->a_raw;
    size_t len = ctx->apdu_len;

    size_t k_at = 0; /* offset of the 0x0800 word */
    if(id && len >= 3 && m[0] == 0x0F) {
        if(m[2] == 0x13 && len >= 35) k_at = 33;
        if(m[2] == 0x12 && len >= 33) k_at = 31;
    }
    if(!k_at) {
        /* Short or unknown frame: say so, show no numbers. */
        return (size_t)snprintf(o, cap, "%sData  no readings\n", k_title);
    }

    uint16_t a = (uint16_t)(((id[0] ^ id[3]) << 8) | (id[1] ^ id[2]));
    uint16_t k = k_key[m[1] & 0x0F];
    uint16_t d = (uint16_t)(le16(m + k_at) - obfuscate(0x0800, a, k));

    uint16_t u = reveal(le16(m + 9), a, k, d);
    uint16_t tu = reveal(le16(m + 11), a, k, d);
    uint16_t c = reveal(le16(m + 13), a, k, d);
    uint16_t tc = reveal(le16(m + 15), a, k, d);

    /* C / tC: this billing period, U / tU: the previous one. */
    return (size_t)snprintf(
        o,
        cap,
        "%sNow  %u.%u u\nPrevious  %u.%u u\nAvgAmb  %u.%02u C\nPrevAmb  %u.%02u C\n",
        k_title,
        c / 10u,
        c % 10u,
        u / 10u,
        u % 10u,
        tc / 100u,
        tc % 100u,
        tu / 100u,
        tu % 100u);
}

static const WmbusMVT k_mvt[] = {{"BMP", 0x34, 0x08}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_bm_hydroclima_v34 = {
    .title = "BMeters Hydroclima",
    .mvt = k_mvt,
    .fn = &(const WmbusDriverFns){.decode_ex = decode_v34},
};
