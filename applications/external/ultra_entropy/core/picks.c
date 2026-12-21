/* Screen outputs. SPDX-License-Identifier: MIT */
#include "picks.h"

#include "oracle_core.h"
#include "sha256.h" /* ue_memzero */

#include <string.h>

const uint8_t password_lengths[PASSWORD_LENGTHS] = {12, 16, 20, 24, 32};
const uint8_t dice_sides[DICE_COUNT] = {2, 4, 6, 8, 10, 12, 20, 100};
const uint8_t diceware_word_counts[DICEWARE_COUNTS] = {4, 5, 6, 7, 8};

static const char* const key_names[KeyFormatCount] = {
    "256 hex",
    "128 hex",
    "256 Base32",
    "256 Base64",
};
static const uint8_t key_bytes[KeyFormatCount] = {32, 16, 32, 32};

void pick_source_init(PickSource* src, PickFill fill, void* ctx) {
    memset(src, 0, sizeof(*src));
    src->fill = fill;
    src->ctx = ctx;
}

void pick_source_wipe(PickSource* src) {
    ue_memzero(src->buf, sizeof(src->buf));
    src->pos = src->len = 0;
}

static bool next_byte(PickSource* src, uint8_t* b) {
    if(src->pos >= src->len) {
        src->len = src->fill(src->ctx, src->buf, sizeof(src->buf));
        src->pos = 0;
        if(src->len == 0) return false;
    }
    *b = src->buf[src->pos];
    src->buf[src->pos++] = 0;
    src->bytes_used++;
    return true;
}

bool pick_uniform(PickSource* src, uint32_t range, uint32_t* out) {
    if(range <= 1) {
        *out = 0;
        return true;
    }
    OracleSampler s;
    oracle_sampler_init(&s, range);
    for(;;) {
        uint8_t b;
        if(!next_byte(src, &b)) return false;
        for(int i = 7; i >= 0; i--) {
            const int32_t v = oracle_sampler_feed(&s, (b >> i) & 1u);
            if(v != ORACLE_PENDING) {
                *out = (uint32_t)v;
                ue_memzero(&s, sizeof(s));
                return true;
            }
        }
    }
}

/* ---- Keys ------------------------------------------------------------- */

const char* key_format_name(KeyFormat f) {
    return f < KeyFormatCount ? key_names[f] : "?";
}

size_t key_text_len(KeyFormat f) {
    switch(f) {
    case KeyHex256:
        return 64;
    case KeyHex128:
        return 32;
    case KeyBase32_256:
        return 52; /* ceil(256 / 5) */
    case KeyBase64_256:
        return 44; /* 4 * ceil(32 / 3), with one '=' */
    default:
        return 0;
    }
}

static void encode_hex(const uint8_t* raw, size_t n, char* out) {
    static const char d[] = "0123456789abcdef";
    for(size_t i = 0; i < n; i++) {
        out[2 * i] = d[raw[i] >> 4];
        out[2 * i + 1] = d[raw[i] & 15];
    }
    out[2 * n] = 0;
}

static void encode_base32(const uint8_t* raw, size_t n, char* out) {
    static const char a[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";
    uint32_t acc = 0;
    int bits = 0;
    size_t o = 0;
    for(size_t i = 0; i < n; i++) {
        acc = (acc << 8) | raw[i];
        bits += 8;
        while(bits >= 5) {
            out[o++] = a[(acc >> (bits - 5)) & 31u];
            bits -= 5;
        }
    }
    if(bits > 0) out[o++] = a[(acc << (5 - bits)) & 31u];
    out[o] = 0;
}

static void encode_base64(const uint8_t* raw, size_t n, char* out) {
    static const char a[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t o = 0;
    for(size_t i = 0; i < n; i += 3) {
        const uint32_t b0 = raw[i];
        const uint32_t b1 = i + 1 < n ? raw[i + 1] : 0;
        const uint32_t b2 = i + 2 < n ? raw[i + 2] : 0;
        const uint32_t v = (b0 << 16) | (b1 << 8) | b2;
        out[o++] = a[(v >> 18) & 63u];
        out[o++] = a[(v >> 12) & 63u];
        out[o++] = i + 1 < n ? a[(v >> 6) & 63u] : '=';
        out[o++] = i + 2 < n ? a[v & 63u] : '=';
    }
    out[o] = 0;
}

void key_encode(KeyFormat f, const uint8_t* raw, char* out) {
    const size_t n = f < KeyFormatCount ? key_bytes[f] : 0;
    switch(f) {
    case KeyHex256:
    case KeyHex128:
        encode_hex(raw, n, out);
        break;
    case KeyBase32_256:
        encode_base32(raw, n, out);
        break;
    case KeyBase64_256:
        encode_base64(raw, n, out);
        break;
    default:
        out[0] = 0;
        break;
    }
}

bool pick_key(PickSource* src, KeyFormat f, char* out, size_t out_size) {
    if(f >= KeyFormatCount || out_size < key_text_len(f) + 1u) return false;
    uint8_t raw[32];
    bool ok = true;
    for(size_t i = 0; i < key_bytes[f] && ok; i++)
        ok = next_byte(src, &raw[i]);
    if(ok) key_encode(f, raw, out);
    ue_memzero(raw, sizeof(raw));
    return ok;
}

/* ---- Passwords ---------------------------------------------------------- */

bool pick_password(PickSource* src, uint32_t len, char* out, size_t out_size) {
    if(len > PASSWORD_MAX_LEN || out_size < len + 1u) return false;
    for(uint32_t i = 0; i < len; i++) {
        uint32_t v;
        if(!pick_uniform(src, PASSWORD_ALPHABET_SIZE, &v)) {
            ue_memzero(out, out_size);
            return false;
        }
        out[i] = (char)('!' + v);
    }
    out[len] = 0;
    return true;
}

/* ---- Strength ------------------------------------------------------------ */

uint32_t pick_strength_decibits(uint32_t choices, uint32_t count) {
    /* log2 in tenths without libm: 10 * log2(x) via repeated squaring of
     * a fixed-point mantissa */
    if(choices <= 1) return 0;
    uint32_t ip = 0;
    uint64_t x = choices;
    while(x >= 2) {
        x >>= 1;
        ip++;
    }
    /* mantissa m = choices / 2^ip in Q16 */
    uint64_t m = ((uint64_t)choices << 16) >> ip;
    uint32_t frac_bits = 0; /* fractional part in 1/1024 */
    for(int i = 0; i < 10; i++) {
        m = (m * m) >> 16;
        frac_bits <<= 1;
        if(m >= (2u << 16)) {
            m >>= 1;
            frac_bits |= 1;
        }
    }
    const uint64_t log2_q10 = ((uint64_t)ip << 10) | frac_bits; /* log2 * 1024 */
    return (uint32_t)((log2_q10 * count * 10u + 512u) / 1024u);
}

/* ---- Diceware -------------------------------------------------------------- */

bool diceware_parse_line(const char* line, char* word, size_t size) {
    if(size == 0) return false;
    const char* p = line;
    while(*p >= '0' && *p <= '9')
        p++;
    if(p == line) p = line; /* no number: the whole line is the word */
    while(*p == ' ' || *p == '\t')
        p++;
    size_t n = 0;
    while(p[n] && p[n] != '\r' && p[n] != '\n')
        n++;
    while(n && (p[n - 1] == ' ' || p[n - 1] == '\t'))
        n--;
    if(n == 0 || n + 1 > size) {
        word[0] = 0;
        return false;
    }
    memcpy(word, p, n);
    word[n] = 0;
    return true;
}
