/* BMeters Hydroclima heat cost allocator, versions 0x34 and 0x33. A port of
 * wmbusmeters `drivers/src/hydroclimav34.xmq` as changed by its PR #2234 (open
 * on 2026-12-30), which was checked against four displays.
 *
 * Unlike the versions engelmann/hydroclima.c reads, the whole payload after
 * CI 0x78 is a manufacturer block:
 *
 *     [0]     0x0F
 *     [1]     seed (low byte of the telegram counter)
 *     [2]     frame type: 0x13 / 0x12 long, 0x17 short (monthly history)
 *     [9]     U, tU, C, tC: 16-bit LE words, obfuscated
 *     [27]    (type 0x12: [25]) three words whose plain values are always
 *             0x0000, 0x001F (4 bytes on) and 0x0800 (6 bytes on)
 *
 *     sent = ((((plain + A) ^ K[seed & 15]) + 0x02D3) ^ X) + D
 *
 * A comes from the address bytes. X differs between installations (0x7ADE and
 * 0x7B28 are known), D has been one of two values. For each D, X follows from
 * the 0x0800 word, and the pair counts only when the other two words come out
 * right too. A short frame has no such words, so it gives no values.
 *
 * Version 0x33 is not in wmbusmeters. The same formula reads the obfuscated
 * telegrams: all 91 public ones (issues #434 and #351, three allocators) pass
 * the check, with plausible temperatures; no display reading is known for them.
 * It also sends the words in the clear, with status 0 at [3] and 0x0800 at [33]:
 * issue #434 has such a telegram with the display readings next to it, and the
 * fork heinzek/wmbusmeters 3f1075a reads it. */

#include "../../engine/driver.h"

#include <stdio.h>
#include <stdint.h>

static uint16_t le16(const uint8_t* p) {
    return (uint16_t)(p[0] | (p[1] << 8));
}

typedef struct {
    uint16_t a, k, x, d;
} Cipher;

/* The part of the formula inside "^ X". */
static uint16_t inner(const Cipher* c, uint16_t plain) {
    return (uint16_t)((uint16_t)((uint16_t)(plain + c->a) ^ c->k) + 0x02D3);
}

/* Not inlined: the pack has next to no room left (src/app/driver_packs.c). */
static __attribute__((noinline)) uint16_t reveal(const Cipher* c, const uint8_t* sent) {
    uint16_t in = (uint16_t)(le16(sent) - c->d) ^ c->x;
    return (uint16_t)((uint16_t)((uint16_t)(in - 0x02D3) ^ c->k) - c->a);
}

/* Take `d`, and the X that the last of the three constant words `w` gives with
 * it; do the other two fit? */
static __attribute__((noinline)) bool fits(Cipher* c, const uint8_t* w, uint16_t d) {
    c->d = d;
    c->x = (uint16_t)(le16(w + 6) - d) ^ inner(c, 0x0800);
    return reveal(c, w) == 0 && reveal(c, w + 4) == 0x001F;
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

    const bool block = len >= 33 && m[0] == 0x0F;
    const bool full = block && len >= 35;
    const bool plain = ctx->version == 0x33 && full && le16(m + 3) == 0 && le16(m + 33) == 0x0800;
    size_t at = 0; /* offset of the 0x0000 word */
    if(full && m[2] == 0x13) at = 27;
    if(block && m[2] == 0x12) at = 25;
    Cipher c;
    bool known = false;
    if(at && id && !plain) {
        c.a = (uint16_t)(((id[0] ^ id[3]) << 8) | (id[1] ^ id[2]));
        c.k = k_key[m[1] & 0x0F];
        known = fits(&c, m + at, 0xCE9A) || fits(&c, m + at, 0x923F);
    }
    if(!known && !plain) {
        /* Short, unknown or unreadable frame: say so, show no numbers. */
        return (size_t)snprintf(o, cap, "%sData  no readings\n", k_title);
    }

    uint16_t w[4]; /* U, tU, C, tC */
    for(size_t i = 0; i < 4; i++) {
        const uint8_t* p = m + 9 + 2 * i;
        w[i] = known ? reveal(&c, p) : le16(p);
    }
    uint16_t u = w[0], tu = w[1], cur = w[2], tc = w[3];

    /* C / tC: this billing period, U / tU: the previous one. */
    return (size_t)snprintf(
        o,
        cap,
        "%sNow  %u.%u u\nPrevious  %u.%u u\nAvgAmb  %u.%02u C\nPrevAmb  %u.%02u C\n",
        k_title,
        cur / 10u,
        cur % 10u,
        u / 10u,
        u % 10u,
        tc / 100u,
        tc % 100u,
        tu / 100u,
        tu % 100u);
}

static const WmbusMVT k_mvt[] = {{"BMP", 0x33, 0x08}, {"BMP", 0x34, 0x08}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_bm_hydroclima_v34 = {
    .title = "BMeters Hydroclima",
    .mvt = k_mvt,
    .fn = &(const WmbusDriverFns){.decode_ex = decode_v34},
};
