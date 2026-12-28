#include "wmbus_compact.h"
#include "wmbus_crc.h"
#include "wmbus_manuf.h"
#include "wmbus_medium.h"

#include <stdio.h>

#include <string.h>

/* === Built-in formats ===================================================
 * The `compact_frame_formats` difvif strings of wmbusmeters
 * `drivers/src/<driver>.xmq`, for the (manufacturer, medium) pairs of each
 * driver's `detect` block (upstream keys them on mfct + type, not version).
 * Signatures are computed from the bytes, never written down. */

typedef struct {
    char manuf[4];
    uint8_t medium;
} CompactMt;

/* kamwater.xmq */
static const CompactMt k_kamwater[] = {
    {"KAM", 0x06},
    {"KAM", 0x16},
    {"KAW", 0x06},
    {"KAW", 0x16},
    {{0}, 0},
};
/* kamheat.xmq */
static const CompactMt k_kamheat[] = {
    {"KAM", 0x04},
    {"KAM", 0x0A},
    {"KAM", 0x0B},
    {"KAM", 0x0C},
    {"KAM", 0x0D},
    {{0}, 0},
};
/* kampress.xmq */
static const CompactMt k_kampress[] = {{"KAM", 0x18}, {{0}, 0}};
/* em24.xmq */
static const CompactMt k_em24[] = {{"KAM", 0x02}, {"GAV", 0x02}, {{0}, 0}};
/* omnipower.xmq */
static const CompactMt k_omnipower[] = {{"KAM", 0x02}, {{0}, 0}};
/* engelmann_faw.xmq */
static const CompactMt k_engelmann_faw[] = {{"EFE", 0x07}, {{0}, 0}};
/* sensostar.xmq */
static const CompactMt k_sensostar[] = {{"EFE", 0x04}, {"EFE", 0x0D}, {{0}, 0}};

/* kamwater.xmq */
static const uint8_t k_f0[] = {0x02, 0xFF, 0x20, 0x04, 0x13, 0x44, 0x13, 0x61, 0x5B, 0x61, 0x67};
static const uint8_t k_f1[] =
    {0x02, 0xFF, 0x20, 0x04, 0x13, 0x92, 0x01, 0x3B, 0xA1, 0x01, 0x5B, 0x81, 0x01, 0xE7, 0xFF, 0x0F};
static const uint8_t k_f2[] = {0x04, 0xFF, 0x23, 0x44, 0x13, 0x52, 0x3B, 0x06, 0xFF,
                               0x1B, 0x42, 0x6C, 0x61, 0x67, 0x51, 0x67, 0x02, 0x3B,
                               0x04, 0x13, 0x81, 0x01, 0xE7, 0xFF, 0x0F};
static const uint8_t k_f3[] = {0x02, 0xFF, 0x20, 0x04, 0x13, 0x44, 0x13, 0x42, 0x6C,
                               0x52, 0x3B, 0x61, 0x5B, 0x61, 0x67, 0x51, 0x67, 0x81,
                               0x01, 0xE7, 0xFF, 0x0F, 0x06, 0xFF, 0x1B};
static const uint8_t k_f4[] =
    {0x02, 0xFF, 0x20, 0x04, 0x13, 0x44, 0x13, 0xA1, 0x01, 0x5B, 0x81, 0x01, 0xE7, 0xFF, 0x0F};
static const uint8_t k_f5[] = {0x02, 0xFF, 0x20, 0x04, 0x13, 0x44, 0x13, 0x61, 0x5B, 0x51, 0x67};
static const uint8_t k_f6[] = {0x02, 0xFF, 0x20, 0x04, 0x13, 0x44, 0x13};
static const uint8_t k_f7[] = {0x02, 0xFF, 0x20, 0x04, 0x13, 0x52, 0x3B};
/* kamwater.xmq, Kamstrup KWM2231 */
static const uint8_t k_f8[] = {0x04, 0xFF, 0x23, 0x04, 0x13, 0x44, 0x13, 0x42, 0x6C, 0x02,
                               0x3B, 0x92, 0x01, 0x3B, 0xA2, 0x01, 0x3B, 0x06, 0xFF, 0x1B,
                               0xA1, 0x01, 0x5B, 0x91, 0x01, 0x5B, 0xA1, 0x01, 0x67};
/* kamheat.xmq: KAM,1c,04 / KAM,30,04 / KAM,30,0c / KAM,34,0c / KAM,39,04 */
static const uint8_t k_f9[] = {0x02, 0xF9, 0xFF, 0x15, 0x04, 0x06, 0x04, 0xEE, 0xFF, 0x07,
                               0x04, 0xEE, 0xFF, 0x08, 0x04, 0x14, 0x84, 0x40, 0x14, 0x84,
                               0x80, 0x40, 0x14, 0x02, 0xFD, 0x17, 0x02, 0x6C, 0x42, 0x6C,
                               0x44, 0x06, 0x44, 0x14, 0xC4, 0x40, 0x14, 0xC4, 0x80, 0x40,
                               0x14, 0x04, 0x3B, 0x02, 0x59, 0x02, 0x5D};
static const uint8_t k_f10[] =
    {0x03, 0x06, 0x43, 0x06, 0x03, 0x14, 0x42, 0x6C, 0x02, 0x2D, 0x01, 0xFF, 0x21};
static const uint8_t k_f11[] =
    {0x03, 0x0E, 0x43, 0x0E, 0x03, 0x13, 0x42, 0x6C, 0x02, 0x2D, 0x01, 0xFF, 0x21};
static const uint8_t k_f12[] = {0x04, 0x06, 0x04, 0xFF, 0x07, 0x04, 0xFF, 0x08, 0x04,
                                0x14, 0x04, 0x3B, 0x02, 0x59, 0x02, 0x5D, 0x04, 0xFF,
                                0x22, 0x02, 0x6C, 0x44, 0x06, 0x44, 0x14, 0x42, 0x6C};
static const uint8_t k_f13[] = {0x04, 0x0F, 0x04, 0xFF, 0x07, 0x04, 0xFF, 0x08, 0x04, 0x14,
                                0x84, 0x40, 0x14, 0x84, 0x80, 0x40, 0x14, 0x04, 0x3B, 0x02,
                                0x59, 0x02, 0x5D, 0x14, 0x2D, 0x84, 0x10, 0x0F, 0x84, 0x20,
                                0x0F, 0x04, 0xFF, 0x22, 0x02, 0x6C, 0x44, 0x0F, 0x44, 0x14,
                                0xC4, 0x40, 0x14, 0xC4, 0x80, 0x40, 0x14, 0x42, 0x6C};
/* kamheat.xmq, MULTICAL 303 heat: sig AE5A */
static const uint8_t k_f14[] = {0x04, 0x06, 0x04, 0x14, 0x04, 0xFF, 0x07, 0x04, 0xFF,
                                0x08, 0x02, 0x59, 0x02, 0x5D, 0x02, 0x3B, 0x02, 0xFF,
                                0x22, 0x02, 0x6C, 0x44, 0x06, 0x44, 0x14, 0x42, 0x6C};
/* wmbusmeters PR #2224 (open on 2026-12-28), MULTICAL 303 in GJ: sig 5714 */
static const uint8_t k_f20[] = {0x04, 0x0F, 0x04, 0x14, 0x04, 0xFF, 0x07, 0x04, 0xFF,
                                0x08, 0x02, 0x59, 0x02, 0x5D, 0x02, 0x3B, 0x02, 0xFF,
                                0x22, 0x02, 0x6C, 0x44, 0x0F, 0x44, 0x14, 0x42, 0x6C};
/* The same PR, KAM,1D,16 flowIQ 2200: sig 3F04 */
static const uint8_t k_f21[] = {0x02, 0xFF, 0x20, 0x04, 0x13, 0x44, 0x13, 0x61, 0x67};
/* kampress.xmq */
static const uint8_t k_f15[] =
    {0x22, 0x69, 0x12, 0x69, 0x02, 0x69, 0x05, 0xFF, 0x09, 0x05, 0xFF, 0x0A, 0x02, 0xFD, 0x17};
/* em24.xmq: sig 2274 */
static const uint8_t k_f16[] = {
    0x04,
    0x05,
    0x04,
    0xFB,
    0x82,
    0x75,
    0x04,
    0x85,
    0x3C,
    0x04,
    0xFB,
    0x82,
    0xF5,
    0x3C,
    0x01,
    0xFD,
    0x17};
/* omnipower.xmq */
static const uint8_t k_f17[] = {0x04, 0x04, 0x04, 0x84, 0x3C, 0x04, 0x2B, 0x04, 0xAB, 0x3C};
/* engelmann_faw.xmq */
static const uint8_t k_f18[] = {0x42, 0x6C, 0x44, 0x13, 0x01, 0xFD, 0x17, 0x84, 0x01, 0x13,
                                0xC4, 0x01, 0x13, 0x84, 0x02, 0x13, 0xC4, 0x02, 0x13, 0x84,
                                0x03, 0x13, 0xC4, 0x03, 0x13, 0x84, 0x04, 0x13, 0xC4, 0x04,
                                0x13, 0x84, 0x05, 0x13, 0xC4, 0x05, 0x13, 0x84, 0x06, 0x13,
                                0xC4, 0x06, 0x13, 0x84, 0x07, 0x13, 0xC4, 0x07, 0x13, 0x84,
                                0x08, 0x13, 0x04, 0x6D, 0x04, 0x13};
/* sensostar.xmq: sig 3947 (wmbusmeters issue #2116) */
static const uint8_t k_f19[] = {
    0x04, 0x6D, 0x04, 0x06, 0x04, 0x13, 0x01, 0xFD, 0x17, 0x42, 0x6C, 0x44, 0x06, 0x84, 0x01, 0x06,
    0xC4, 0x01, 0x06, 0x84, 0x02, 0x06, 0xC4, 0x02, 0x06, 0x84, 0x03, 0x06, 0xC4, 0x03, 0x06, 0x84,
    0x04, 0x06, 0xC4, 0x04, 0x06, 0x84, 0x05, 0x06, 0xC4, 0x05, 0x06, 0x84, 0x06, 0x06, 0xC4, 0x06,
    0x06, 0x84, 0x07, 0x06, 0xC4, 0x07, 0x06, 0x84, 0x08, 0x06, 0xC4, 0x08, 0x06, 0x84, 0x09, 0x06,
    0xC4, 0x09, 0x06, 0x84, 0x0A, 0x06, 0xC4, 0x0A, 0x06, 0x84, 0x0B, 0x06, 0xC4, 0x0B, 0x06, 0x84,
    0x0C, 0x06, 0xC4, 0x0C, 0x06, 0x84, 0x0D, 0x06, 0xC4, 0x0D, 0x06, 0x84, 0x0E, 0x06, 0xC4, 0x0E,
    0x06, 0x84, 0x0F, 0x06, 0xC4, 0x0F, 0x06, 0x03, 0xFD, 0x0C, 0x02, 0xFD, 0x0B};

typedef struct {
    const uint8_t* b;
    uint8_t len;
    const CompactMt* mt;
} CompactFormat;

#define F(arr, mt) {arr, (uint8_t)sizeof(arr), mt}
static const CompactFormat k_formats[] = {
    F(k_f0, k_kamwater), F(k_f1, k_kamwater),   F(k_f2, k_kamwater),       F(k_f3, k_kamwater),
    F(k_f4, k_kamwater), F(k_f5, k_kamwater),   F(k_f6, k_kamwater),       F(k_f7, k_kamwater),
    F(k_f8, k_kamwater), F(k_f9, k_kamheat),    F(k_f10, k_kamheat),       F(k_f11, k_kamheat),
    F(k_f12, k_kamheat), F(k_f13, k_kamheat),   F(k_f14, k_kamheat),       F(k_f15, k_kampress),
    F(k_f16, k_em24),    F(k_f17, k_omnipower), F(k_f18, k_engelmann_faw), F(k_f19, k_sensostar),
    F(k_f20, k_kamheat), F(k_f21, k_kamwater),
};
#undef F
#define FORMAT_COUNT (sizeof(k_formats) / sizeof(k_formats[0]))

/* === Record headers ===================================================== */

/* Data bytes for a DIF; -1 for LVAR (0x0D) and the special functions
 * (0x0F), which a compact format can't describe. */
static int dif_data_len(uint8_t dif) {
    static const int8_t k_len[16] = {0, 1, 2, 3, 4, 4, 6, 8, 0, 1, 2, 3, 4, -1, 6, -1};
    return k_len[dif & 0x0F];
}

/* Length of the DIF/DIFE/VIF/VIFE header at p, 0 if malformed or a
 * plain-text VIF. At most 10 DIFEs and 10 VIFEs, as wmbusmeters. */
static size_t header_len(const uint8_t* p, size_t n) {
    size_t i = 0;
    if(n == 0) return 0;
    uint8_t b = p[i++];
    for(int k = 0; b & 0x80; k++) {
        if(k >= 10 || i >= n) return 0;
        b = p[i++];
    }
    if(i >= n) return 0;
    uint8_t vif = p[i++];
    if((vif & 0x7F) == 0x7C) return 0;
    b = vif;
    for(int k = 0; b & 0x80; k++) {
        if(k >= 10 || i >= n) return 0;
        b = p[i++];
    }
    return i;
}

/* === Public API ========================================================= */

void wmbus_compact_init(WmbusCompactCache* c) {
    if(c) memset(c, 0, sizeof(*c));
}

bool wmbus_ci_is_compact(uint8_t ci) {
    return ci == 0x79 || ci == 0x7B || ci == 0x73;
}

uint8_t wmbus_ci_full_of(uint8_t ci) {
    switch(ci) {
    case 0x79:
        return 0x78;
    case 0x7B:
        return 0x7A;
    case 0x73:
        return 0x72;
    default:
        return ci;
    }
}

size_t wmbus_compact_format(const uint8_t* rec, size_t n, uint8_t* fmt, size_t cap) {
    if(!rec || !fmt) return 0;
    size_t i = 0, o = 0;
    while(i < n) {
        uint8_t dif = rec[i];
        if(dif == 0x2F) {
            i++;
            continue;
        }
        if((dif & 0x0F) == 0x0F) break; /* 0F / 1F manufacturer data */
        size_t hl = header_len(rec + i, n - i);
        int dl = dif_data_len(dif);
        if(!hl || dl < 0 || hl + (size_t)dl > n - i || o + hl > cap) return 0;
        memcpy(fmt + o, rec + i, hl);
        o += hl;
        i += hl + (size_t)dl;
    }
    return o;
}

static bool mt_matches(const CompactMt* mt, const char code[4], uint8_t medium) {
    for(; mt->manuf[0]; mt++)
        if(memcmp(mt->manuf, code, 3) == 0 && mt->medium == medium) return true;
    return false;
}

static bool
    builtin_lookup(uint16_t manuf, uint8_t medium, uint16_t sig, const uint8_t** fmt, size_t* len) {
    char code[4];
    wmbus_manuf_decode(manuf, code);
    for(size_t k = 0; k < FORMAT_COUNT; k++) {
        const CompactFormat* f = &k_formats[k];
        if(!mt_matches(f->mt, code, medium)) continue;
        if(wmbus_crc(f->b, f->len) != sig) continue;
        *fmt = f->b;
        *len = f->len;
        return true;
    }
    return false;
}

/* Offset of the ring entry with `sig`, or -1. */
static int ring_find(const WmbusCompactCache* c, uint16_t sig) {
    size_t p = 0;
    while(p + 3 <= c->used) {
        size_t len = c->pool[p + 2];
        if(p + 3 + len > c->used) break;
        if((uint16_t)(c->pool[p] | (c->pool[p + 1] << 8)) == sig) return (int)p;
        p += 3 + len;
    }
    return -1;
}

static void ring_drop(WmbusCompactCache* c, size_t p) {
    size_t sz = 3u + c->pool[p + 2];
    memmove(c->pool + p, c->pool + p + sz, c->used - p - sz);
    c->used = (uint16_t)(c->used - sz);
}

void wmbus_compact_learn(
    WmbusCompactCache* c,
    uint16_t manuf,
    uint8_t medium,
    const uint8_t* rec,
    size_t n) {
    if(!c) return;
    uint8_t fmt[WMBUS_COMPACT_POOL - 3];
    size_t len = wmbus_compact_format(rec, n, fmt, sizeof(fmt));
    if(!len) return;
    uint16_t sig = wmbus_crc(fmt, len);
    const uint8_t* bf;
    size_t bl;
    if(builtin_lookup(manuf, medium, sig, &bf, &bl)) return;
    int at = ring_find(c, sig);
    if(at >= 0) {
        if(c->pool[at + 2] == len && memcmp(c->pool + at + 3, fmt, len) == 0) return;
        ring_drop(c, (size_t)at); /* same sig, other format: newest wins */
    }
    while(c->used + 3 + len > WMBUS_COMPACT_POOL)
        ring_drop(c, 0);
    uint8_t* e = c->pool + c->used;
    e[0] = (uint8_t)sig;
    e[1] = (uint8_t)(sig >> 8);
    e[2] = (uint8_t)len;
    memcpy(e + 3, fmt, len);
    c->used = (uint16_t)(c->used + 3 + len);
}

WmbusCompactResult wmbus_compact_expand(
    const WmbusCompactCache* c,
    uint16_t manuf,
    uint8_t medium,
    const uint8_t* data,
    size_t n,
    size_t enc_end,
    uint8_t* out,
    size_t cap,
    size_t* out_len,
    uint16_t* sig_out) {
    if(out_len) *out_len = 0;
    if(!data || n < 2 || !out) return WmbusCompactMalformed;
    uint16_t sig = (uint16_t)(data[0] | (data[1] << 8));
    if(sig_out) *sig_out = sig;

    const uint8_t* fmt = NULL;
    size_t fl = 0;
    if(!builtin_lookup(manuf, medium, sig, &fmt, &fl)) {
        int at = c ? ring_find(c, sig) : -1;
        if(at < 0) return WmbusCompactUnknownFormat;
        fl = c->pool[at + 2];
        fmt = c->pool + at + 3;
    }
    if(n < 4) return WmbusCompactMalformed;
    uint16_t dcrc = (uint16_t)(data[2] | (data[3] << 8));

    size_t fi = 0, di = 4, o = 0;
    while(fi < fl) {
        /* Idle fillers that pad the encrypted blocks before data sent in
         * clear (wmbusmeters parseDV, tpl_encrypted_end_offset). */
        if(enc_end > di && enc_end <= n) {
            size_t k = di;
            while(k < enc_end && data[k] == 0x2F)
                k++;
            if(k == enc_end) di = enc_end;
        }
        if(fmt[fi] == 0x2F) {
            if(o >= cap) return WmbusCompactMalformed;
            out[o++] = 0x2F;
            fi++;
            continue;
        }
        size_t hl = header_len(fmt + fi, fl - fi);
        int dl = dif_data_len(fmt[fi]);
        if(!hl || dl < 0) return WmbusCompactMalformed;
        if((size_t)dl > n - di || o + hl + (size_t)dl > cap) return WmbusCompactMalformed;
        memcpy(out + o, fmt + fi, hl);
        o += hl;
        fi += hl;
        memcpy(out + o, data + di, (size_t)dl);
        o += (size_t)dl;
        di += (size_t)dl;
    }
    /* Anything left must be filler: other bytes mean the format is wrong. */
    for(; di < n; di++)
        if(data[di] != 0x2F) return WmbusCompactMalformed;
    if(wmbus_crc(out, o) != dcrc) return WmbusCompactCrcMismatch;
    if(out_len) *out_len = o;
    return WmbusCompactOk;
}

size_t wmbus_compact_render_fail(
    WmbusCompactResult r,
    uint16_t manuf,
    uint8_t medium,
    uint16_t sig,
    char* out,
    size_t cap) {
    if(!out || cap == 0) return 0;
    const char* why = "malformed";
    if(r == WmbusCompactUnknownFormat)
        why = "wait full frame";
    else if(r == WmbusCompactCrcMismatch)
        why = "CRC mismatch";
    char code[4];
    wmbus_manuf_decode(manuf, code);
    int n = snprintf(
        out,
        cap,
        "%s %s compact\nStatus  %s\nFormat  %04X\n",
        code,
        wmbus_medium_str(medium),
        why,
        sig);
    if(n < 0) {
        out[0] = 0;
        return 0;
    }
    return (size_t)n < cap ? (size_t)n : cap - 1;
}
