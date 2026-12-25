#include "ed25519_compact.h"

#include <string.h>

/* =========================================================================
 * SHA-256 (FIPS 180-4)
 * ========================================================================= */

static const uint32_t k_sha256[64] = {
    0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU, 0x59f111f1U, 0x923f82a4U,
    0xab1c5ed5U, 0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U, 0x72be5d74U, 0x80deb1feU,
    0x9bdc06a7U, 0xc19bf174U, 0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU, 0x2de92c6fU,
    0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU, 0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U,
    0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U, 0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU,
    0x53380d13U, 0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U, 0xa2bfe8a1U, 0xa81a664bU,
    0xc24b8b70U, 0xc76c51a3U, 0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U, 0x19a4c116U,
    0x1e376c08U, 0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
    0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U, 0x90befffaU, 0xa4506cebU, 0xbef9a3f7U,
    0xc67178f2U,
};

static inline uint32_t rotr32(uint32_t x, unsigned n) {
    return (x >> n) | (x << (32U - n));
}

static void sha256_transform(uint32_t state[8], const uint8_t block[64]) {
    uint32_t w[64];
    for(size_t i = 0; i < 16; i++) {
        w[i] = ((uint32_t)block[i * 4] << 24) | ((uint32_t)block[i * 4 + 1] << 16) |
               ((uint32_t)block[i * 4 + 2] << 8) | ((uint32_t)block[i * 4 + 3]);
    }
    for(size_t i = 16; i < 64; i++) {
        uint32_t s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }

    uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
    uint32_t e = state[4], f = state[5], g = state[6], h = state[7];

    for(size_t i = 0; i < 64; i++) {
        uint32_t S1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t temp1 = h + S1 + ch + k_sha256[i] + w[i];
        uint32_t S0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t temp2 = S0 + maj;

        h = g;
        g = f;
        f = e;
        e = d + temp1;
        d = c;
        c = b;
        b = a;
        a = temp1 + temp2;
    }

    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
    state[4] += e;
    state[5] += f;
    state[6] += g;
    state[7] += h;
}

void bc_sha256_init(BcSha256Ctx* ctx) {
    ctx->state[0] = 0x6a09e667U;
    ctx->state[1] = 0xbb67ae85U;
    ctx->state[2] = 0x3c6ef372U;
    ctx->state[3] = 0xa54ff53aU;
    ctx->state[4] = 0x510e527fU;
    ctx->state[5] = 0x9b05688cU;
    ctx->state[6] = 0x1f83d9abU;
    ctx->state[7] = 0x5be0cd19U;
    ctx->total_len = 0;
    ctx->buf_len = 0;
}

void bc_sha256_update(BcSha256Ctx* ctx, const uint8_t* data, size_t len) {
    if(!data || len == 0) return;
    ctx->total_len += (uint64_t)len;
    size_t pos = 0;
    if(ctx->buf_len > 0) {
        size_t take = 64 - ctx->buf_len;
        if(take > len) take = len;
        memcpy(ctx->buf + ctx->buf_len, data, take);
        ctx->buf_len += take;
        pos += take;
        if(ctx->buf_len == 64) {
            sha256_transform(ctx->state, ctx->buf);
            ctx->buf_len = 0;
        }
    }
    while(len - pos >= 64) {
        sha256_transform(ctx->state, data + pos);
        pos += 64;
    }
    if(pos < len) {
        ctx->buf_len = len - pos;
        memcpy(ctx->buf, data + pos, ctx->buf_len);
    }
}

void bc_sha256_final(BcSha256Ctx* ctx, uint8_t out[SHA256_DIGEST_SIZE]) {
    size_t rem = ctx->buf_len;
    ctx->buf[rem++] = 0x80;
    if(rem > 56) {
        memset(ctx->buf + rem, 0, 64 - rem);
        sha256_transform(ctx->state, ctx->buf);
        rem = 0;
    }
    memset(ctx->buf + rem, 0, 56 - rem);
    uint64_t bit_len = ctx->total_len * 8ULL;
    for(int i = 0; i < 8; i++) {
        ctx->buf[56 + i] = (uint8_t)(bit_len >> (56 - i * 8));
    }
    sha256_transform(ctx->state, ctx->buf);

    for(size_t i = 0; i < 8; i++) {
        out[i * 4] = (uint8_t)(ctx->state[i] >> 24);
        out[i * 4 + 1] = (uint8_t)(ctx->state[i] >> 16);
        out[i * 4 + 2] = (uint8_t)(ctx->state[i] >> 8);
        out[i * 4 + 3] = (uint8_t)(ctx->state[i]);
    }
}

void bc_sha256(const uint8_t* data, size_t len, uint8_t out[SHA256_DIGEST_SIZE]) {
    BcSha256Ctx ctx;
    bc_sha256_init(&ctx);
    bc_sha256_update(&ctx, data, len);
    bc_sha256_final(&ctx, out);
}

void bc_hmac_sha256(
    const uint8_t* key,
    size_t key_len,
    const uint8_t* data,
    size_t data_len,
    uint8_t out[SHA256_DIGEST_SIZE]) {
    uint8_t k_pad[64];
    memset(k_pad, 0, sizeof(k_pad));
    if(key_len > 64) {
        bc_sha256(key, key_len, k_pad);
    } else if(key && key_len > 0) {
        memcpy(k_pad, key, key_len);
    }

    uint8_t pad[64];
    for(size_t i = 0; i < 64; i++)
        pad[i] = k_pad[i] ^ 0x36U;

    BcSha256Ctx ctx;
    uint8_t inner[SHA256_DIGEST_SIZE];
    bc_sha256_init(&ctx);
    bc_sha256_update(&ctx, pad, 64);
    if(data && data_len > 0) bc_sha256_update(&ctx, data, data_len);
    bc_sha256_final(&ctx, inner);

    for(size_t i = 0; i < 64; i++)
        pad[i] = k_pad[i] ^ 0x5cU;
    bc_sha256_init(&ctx);
    bc_sha256_update(&ctx, pad, 64);
    bc_sha256_update(&ctx, inner, sizeof(inner));
    bc_sha256_final(&ctx, out);

    memset(k_pad, 0, sizeof(k_pad));
    memset(pad, 0, sizeof(pad));
    memset(inner, 0, sizeof(inner));
}

/* =========================================================================
 * SHA-512 (FIPS 180-4)
 * ========================================================================= */

static const uint64_t k_sha512[80] = {
    0x428a2f98d728ae22ULL, 0x7137449123ef65cdULL, 0xb5c0fbcfec4d3b2fULL, 0xe9b5dba58189dbbcULL,
    0x3956c25bf348b538ULL, 0x59f111f1b605d019ULL, 0x923f82a4af194f9bULL, 0xab1c5ed5da6d8118ULL,
    0xd807aa98a3030242ULL, 0x12835b0145706fbeULL, 0x243185be4ee4b28cULL, 0x550c7dc3d5ffb4e2ULL,
    0x72be5d74f27b896fULL, 0x80deb1fe3b1696b1ULL, 0x9bdc06a725c71235ULL, 0xc19bf174cf692694ULL,
    0xe49b69c19ef14ad2ULL, 0xefbe4786384f25e3ULL, 0x0fc19dc68b8cd5b5ULL, 0x240ca1cc77ac9c65ULL,
    0x2de92c6f592b0275ULL, 0x4a7484aa6ea6e483ULL, 0x5cb0a9dcbd41fbd4ULL, 0x76f988da831153b5ULL,
    0x983e5152ee66dfabULL, 0xa831c66d2db43210ULL, 0xb00327c898fb213fULL, 0xbf597fc7beef0ee4ULL,
    0xc6e00bf33da88fc2ULL, 0xd5a79147930aa725ULL, 0x06ca6351e003826fULL, 0x142929670a0e6e70ULL,
    0x27b70a8546d22ffcULL, 0x2e1b21385c26c926ULL, 0x4d2c6dfc5ac42aedULL, 0x53380d139d95b3dfULL,
    0x650a73548baf63deULL, 0x766a0abb3c77b2a8ULL, 0x81c2c92e47edaee6ULL, 0x92722c851482353bULL,
    0xa2bfe8a14cf10364ULL, 0xa81a664bbc423001ULL, 0xc24b8b70d0f89791ULL, 0xc76c51a30654be30ULL,
    0xd192e819d6ef5218ULL, 0xd69906245565a910ULL, 0xf40e35855771202aULL, 0x106aa07032bbd1b8ULL,
    0x19a4c116b8d2d0c8ULL, 0x1e376c085141ab53ULL, 0x2748774cdf8eeb99ULL, 0x34b0bcb5e19b48a8ULL,
    0x391c0cb3c5c95a63ULL, 0x4ed8aa4ae3418acbULL, 0x5b9cca4f7763e373ULL, 0x682e6ff3d6b2b8a3ULL,
    0x748f82ee5defb2fcULL, 0x78a5636f43172f60ULL, 0x84c87814a1f0ab72ULL, 0x8cc702081a6439ecULL,
    0x90befffa23631e28ULL, 0xa4506cebde82bde9ULL, 0xbef9a3f7b2c67915ULL, 0xc67178f2e372532bULL,
    0xca273eceea26619cULL, 0xd186b8c721c0c207ULL, 0xeada7dd6cde0eb1eULL, 0xf57d4f7fee6ed178ULL,
    0x06f067aa72176fbaULL, 0x0a637dc5a2c898a6ULL, 0x113f9804bef90daeULL, 0x1b710b35131c471bULL,
    0x28db77f523047d84ULL, 0x32caab7b40c72493ULL, 0x3c9ebe0a15c9bebcULL, 0x431d67c49c100d4cULL,
    0x4cc5d4becb3e42b6ULL, 0x597f299cfc657e2aULL, 0x5fcb6fab3ad6faecULL, 0x6c44198c4a475817ULL,
};

static inline uint64_t rotr64(uint64_t x, unsigned n) {
    return (x >> n) | (x << (64U - n));
}

static uint64_t load_be64(const uint8_t* p) {
    return ((uint64_t)p[0] << 56) | ((uint64_t)p[1] << 48) | ((uint64_t)p[2] << 40) |
           ((uint64_t)p[3] << 32) | ((uint64_t)p[4] << 24) | ((uint64_t)p[5] << 16) |
           ((uint64_t)p[6] << 8) | ((uint64_t)p[7]);
}

static void store_be64(uint8_t* p, uint64_t v) {
    p[0] = (uint8_t)(v >> 56);
    p[1] = (uint8_t)(v >> 48);
    p[2] = (uint8_t)(v >> 40);
    p[3] = (uint8_t)(v >> 32);
    p[4] = (uint8_t)(v >> 24);
    p[5] = (uint8_t)(v >> 16);
    p[6] = (uint8_t)(v >> 8);
    p[7] = (uint8_t)(v);
}

static void sha512_transform(uint64_t state[8], const uint8_t block[128]) {
    uint64_t w[80];
    for(size_t i = 0; i < 16; i++) {
        w[i] = load_be64(block + i * 8);
    }
    for(size_t i = 16; i < 80; i++) {
        uint64_t s0 = rotr64(w[i - 15], 1) ^ rotr64(w[i - 15], 8) ^ (w[i - 15] >> 7);
        uint64_t s1 = rotr64(w[i - 2], 19) ^ rotr64(w[i - 2], 61) ^ (w[i - 2] >> 6);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }

    uint64_t a = state[0], b = state[1], c = state[2], d = state[3];
    uint64_t e = state[4], f = state[5], g = state[6], h = state[7];

    for(size_t i = 0; i < 80; i++) {
        uint64_t S1 = rotr64(e, 14) ^ rotr64(e, 18) ^ rotr64(e, 41);
        uint64_t ch = (e & f) ^ ((~e) & g);
        uint64_t temp1 = h + S1 + ch + k_sha512[i] + w[i];
        uint64_t S0 = rotr64(a, 28) ^ rotr64(a, 34) ^ rotr64(a, 39);
        uint64_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint64_t temp2 = S0 + maj;

        h = g;
        g = f;
        f = e;
        e = d + temp1;
        d = c;
        c = b;
        b = a;
        a = temp1 + temp2;
    }

    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
    state[4] += e;
    state[5] += f;
    state[6] += g;
    state[7] += h;
}

void bc_sha512_init(BcSha512Ctx* ctx) {
    ctx->state[0] = 0x6a09e667f3bcc908ULL;
    ctx->state[1] = 0xbb67ae8584caa73bULL;
    ctx->state[2] = 0x3c6ef372fe94f82bULL;
    ctx->state[3] = 0xa54ff53a5f1d36f1ULL;
    ctx->state[4] = 0x510e527fade682d1ULL;
    ctx->state[5] = 0x9b05688c2b3e6c1fULL;
    ctx->state[6] = 0x1f83d9abfb41bd6bULL;
    ctx->state[7] = 0x5be0cd19137e2179ULL;
    ctx->count[0] = 0;
    ctx->count[1] = 0;
}

void bc_sha512_update(BcSha512Ctx* ctx, const uint8_t* data, size_t len) {
    size_t idx = (size_t)(ctx->count[0] & 127U);
    uint64_t prev = ctx->count[0];
    ctx->count[0] += (uint64_t)len;
    if(ctx->count[0] < prev) {
        ctx->count[1]++;
    }

    if(idx > 0 && idx + len >= 128) {
        size_t take = 128 - idx;
        memcpy(ctx->buf + idx, data, take);
        sha512_transform(ctx->state, ctx->buf);
        data += take;
        len -= take;
        idx = 0;
    }
    while(len >= 128) {
        sha512_transform(ctx->state, data);
        data += 128;
        len -= 128;
    }
    if(len > 0) {
        memcpy(ctx->buf + idx, data, len);
    }
}

void bc_sha512_final(BcSha512Ctx* ctx, uint8_t out[SHA512_DIGEST_SIZE]) {
    size_t idx = (size_t)(ctx->count[0] & 127U);
    uint64_t bits_lo = ctx->count[0] << 3;
    uint64_t bits_hi = (ctx->count[1] << 3) | (ctx->count[0] >> 61);

    ctx->buf[idx++] = 0x80;
    if(idx > 112) {
        memset(ctx->buf + idx, 0, 128 - idx);
        sha512_transform(ctx->state, ctx->buf);
        idx = 0;
    }
    memset(ctx->buf + idx, 0, 112 - idx);
    store_be64(ctx->buf + 112, bits_hi);
    store_be64(ctx->buf + 120, bits_lo);
    sha512_transform(ctx->state, ctx->buf);

    for(size_t i = 0; i < 8; i++) {
        store_be64(out + i * 8, ctx->state[i]);
    }
}

void bc_sha512(const uint8_t* data, size_t len, uint8_t out[SHA512_DIGEST_SIZE]) {
    BcSha512Ctx ctx;
    bc_sha512_init(&ctx);
    bc_sha512_update(&ctx, data, len);
    bc_sha512_final(&ctx, out);
}

/* =========================================================================
 * GF(2^255 - 19), X25519, and Ed25519 (TweetNaCl-derived compact arithmetic)
 * ========================================================================= */

typedef int64_t gf[16];

static const gf gf0 = {0};
static const gf gf1 = {1};
static const gf _121665 = {0xDB41, 1};
static const gf D = {
    0x78a3,
    0x1359,
    0x4dca,
    0x75eb,
    0xd8ab,
    0x4141,
    0x0a4d,
    0x0070,
    0xe898,
    0x7779,
    0x4079,
    0x8cc7,
    0xfe73,
    0x2b6f,
    0x6cee,
    0x5203,
};
static const gf D2 = {
    0xf159,
    0x26b2,
    0x9b94,
    0xebd6,
    0xb156,
    0x8283,
    0x149a,
    0x00e0,
    0xd130,
    0xeef3,
    0x80f2,
    0x198e,
    0xfce7,
    0x56df,
    0xd9dc,
    0x2406,
};
static const gf X_BASE = {
    0xd51a,
    0x8f25,
    0x2d60,
    0xc956,
    0xa7b2,
    0x9525,
    0xc760,
    0x692c,
    0xdc5c,
    0xfdd6,
    0xe231,
    0xc0a4,
    0x53fe,
    0xcd6e,
    0x36d3,
    0x2169,
};
static const gf Y_BASE = {
    0x6658,
    0x6666,
    0x6666,
    0x6666,
    0x6666,
    0x6666,
    0x6666,
    0x6666,
    0x6666,
    0x6666,
    0x6666,
    0x6666,
    0x6666,
    0x6666,
    0x6666,
    0x6666,
};
static const gf I_CONST = {
    0xa0b0,
    0x4a0e,
    0x1b27,
    0xc4ee,
    0xe478,
    0xad2f,
    0x1806,
    0x2f43,
    0xd7a7,
    0x3dfb,
    0x0099,
    0x2b4d,
    0xdf0b,
    0x4fc1,
    0x2480,
    0x2b83,
};

static const uint8_t L_ORDER[32] = {
    0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58, 0xd6, 0x9c, 0xf7, 0xa2, 0xde, 0xf9, 0xde, 0x14,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10,
};

static void set25519(gf r, const gf a) {
    for(int i = 0; i < 16; i++)
        r[i] = a[i];
}

static void car25519(gf o) {
    for(int i = 0; i < 16; i++) {
        o[i] += (1LL << 16);
        int64_t c = o[i] >> 16;
        o[(i + 1) * (i < 15)] += c - 1 + 37 * (c - 1) * (i == 15);
        o[i] -= c << 16;
    }
}

static void sel25519(gf p, gf q, int b) {
    int64_t c = ~(int64_t)(b - 1);
    for(int i = 0; i < 16; i++) {
        int64_t t = c & (p[i] ^ q[i]);
        p[i] ^= t;
        q[i] ^= t;
    }
}

static void pack25519(uint8_t o[32], const gf n) {
    gf m, t;
    for(int i = 0; i < 16; i++)
        t[i] = n[i];
    car25519(t);
    car25519(t);
    car25519(t);
    for(int j = 0; j < 2; j++) {
        m[0] = t[0] - 0xffed;
        for(int i = 1; i < 15; i++) {
            m[i] = t[i] - 0xffff - ((m[i - 1] >> 16) & 1);
            m[i - 1] &= 0xffff;
        }
        m[15] = t[15] - 0x7fff - ((m[14] >> 16) & 1);
        int b = (int)((m[15] >> 16) & 1);
        m[14] &= 0xffff;
        sel25519(t, m, 1 - b);
    }
    for(int i = 0; i < 16; i++) {
        o[2 * i] = (uint8_t)(t[i] & 0xff);
        o[2 * i + 1] = (uint8_t)(t[i] >> 8);
    }
}

static int neq25519(const gf a, const gf b) {
    uint8_t c[32], d[32];
    pack25519(c, a);
    pack25519(d, b);
    uint8_t diff = 0;
    for(int i = 0; i < 32; i++)
        diff |= (uint8_t)(c[i] ^ d[i]);
    return diff != 0;
}

static uint8_t par25519(const gf a) {
    uint8_t d[32];
    pack25519(d, a);
    return (uint8_t)(d[0] & 1);
}

static void unpack25519(gf o, const uint8_t n[32]) {
    for(int i = 0; i < 16; i++) {
        o[i] = (int64_t)n[2 * i] + ((int64_t)n[2 * i + 1] << 8);
    }
    o[15] &= 0x7fff;
}

static void gf_add(gf o, const gf a, const gf b) {
    for(int i = 0; i < 16; i++)
        o[i] = a[i] + b[i];
}

static void gf_sub(gf o, const gf a, const gf b) {
    for(int i = 0; i < 16; i++)
        o[i] = a[i] - b[i];
}

static void gf_mul(gf o, const gf a, const gf b) {
    int64_t t[31];
    for(int i = 0; i < 31; i++)
        t[i] = 0;
    for(int i = 0; i < 16; i++) {
        for(int j = 0; j < 16; j++) {
            t[i + j] += a[i] * b[j];
        }
    }
    for(int i = 0; i < 15; i++)
        t[i] += 38 * t[i + 16];
    for(int i = 0; i < 16; i++)
        o[i] = t[i];
    car25519(o);
    car25519(o);
}

static void gf_sqr(gf o, const gf a) {
    gf_mul(o, a, a);
}

static void inv25519(gf o, const gf i_in) {
    gf c;
    for(int a = 0; a < 16; a++)
        c[a] = i_in[a];
    for(int a = 253; a >= 0; a--) {
        gf_sqr(c, c);
        if(a != 2 && a != 4) gf_mul(c, c, i_in);
    }
    for(int a = 0; a < 16; a++)
        o[a] = c[a];
}

static void pow2523(gf o, const gf i_in) {
    gf c;
    for(int a = 0; a < 16; a++)
        c[a] = i_in[a];
    for(int a = 250; a >= 0; a--) {
        gf_sqr(c, c);
        if(a != 1) gf_mul(c, c, i_in);
    }
    for(int a = 0; a < 16; a++)
        o[a] = c[a];
}

/* X25519 scalar multiplication with arbitrary u-coordinate (RFC 7748) */
bool bc_x25519_shared_secret(
    uint8_t out[X25519_KEY_SIZE],
    const uint8_t secret[X25519_KEY_SIZE],
    const uint8_t peer_pub[X25519_KEY_SIZE]) {
    uint8_t z[32];
    memcpy(z, secret, 32);
    z[0] &= 248;
    z[31] = (uint8_t)((z[31] & 127) | 64);

    uint8_t u_bytes[32];
    memcpy(u_bytes, peer_pub, 32);
    u_bytes[31] &= 127;

    gf x;
    unpack25519(x, u_bytes);
    gf a, b, c, d, e, f;
    for(int i = 0; i < 16; i++) {
        a[i] = 0;
        b[i] = x[i];
        c[i] = 0;
        d[i] = 0;
    }
    a[0] = 1;
    d[0] = 1;

    for(int i = 254; i >= 0; i--) {
        int r = (z[i >> 3] >> (i & 7)) & 1;
        sel25519(a, b, r);
        sel25519(c, d, r);
        gf_add(e, a, c);
        gf_sub(a, a, c);
        gf_add(c, b, d);
        gf_sub(b, b, d);
        gf_sqr(d, e);
        gf_sqr(f, a);
        gf_mul(a, c, a);
        gf_mul(c, b, e);
        gf_add(e, a, c);
        gf_sub(a, a, c);
        gf_sqr(b, a);
        gf_sub(c, d, f);
        gf_mul(a, c, _121665);
        gf_add(a, a, d);
        gf_mul(c, c, a);
        gf_mul(a, d, f);
        gf_mul(d, b, x);
        gf_sqr(b, e);
        sel25519(a, b, r);
        sel25519(c, d, r);
    }
    inv25519(c, c);
    gf_mul(a, a, c);
    pack25519(out, a);
    memset(z, 0, sizeof(z));

    uint8_t acc = 0;
    for(size_t i = 0; i < X25519_KEY_SIZE; i++)
        acc |= out[i];
    return acc != 0;
}

/* X25519 scalar multiplication with basepoint 9 */
void bc_x25519_public_key(uint8_t pub[X25519_KEY_SIZE], const uint8_t secret[X25519_KEY_SIZE]) {
    static const uint8_t basepoint[X25519_KEY_SIZE] = {9};
    bc_x25519_shared_secret(pub, secret, basepoint);
}

/* Ed25519 point operations in extended homogeneous coordinates (X:Y:Z:T) */
static void ed_add(gf p[4], gf q[4]) {
    gf a, b, c, d, t, e, f, g, h;
    gf_sub(a, p[1], p[0]);
    gf_sub(t, q[1], q[0]);
    gf_mul(a, a, t);
    gf_add(b, p[0], p[1]);
    gf_add(t, q[0], q[1]);
    gf_mul(b, b, t);
    gf_mul(c, p[3], q[3]);
    gf_mul(c, c, D2);
    gf_mul(d, p[2], q[2]);
    gf_add(d, d, d);
    gf_sub(e, b, a);
    gf_sub(f, d, c);
    gf_add(g, d, c);
    gf_add(h, b, a);

    gf_mul(p[0], e, f);
    gf_mul(p[1], h, g);
    gf_mul(p[2], g, f);
    gf_mul(p[3], e, h);
}

static void ed_cswap(gf p[4], gf q[4], uint8_t b) {
    for(int i = 0; i < 4; i++)
        sel25519(p[i], q[i], b);
}

static void ed_pack(uint8_t r[32], gf p[4]) {
    gf tx, ty, zi;
    inv25519(zi, p[2]);
    gf_mul(tx, p[0], zi);
    gf_mul(ty, p[1], zi);
    pack25519(r, ty);
    r[31] ^= (uint8_t)(par25519(tx) << 7);
}

static void ed_scalarmult(gf p[4], gf q[4], const uint8_t s[32]) {
    set25519(p[0], gf0);
    set25519(p[1], gf1);
    set25519(p[2], gf1);
    set25519(p[3], gf0);
    for(int i = 255; i >= 0; i--) {
        uint8_t b = (uint8_t)((s[i / 8] >> (i & 7)) & 1);
        ed_cswap(p, q, b);
        ed_add(q, p);
        ed_add(p, p);
        ed_cswap(p, q, b);
    }
}

static void ed_scalarbase(gf p[4], const uint8_t s[32]) {
    gf q[4];
    set25519(q[0], X_BASE);
    set25519(q[1], Y_BASE);
    set25519(q[2], gf1);
    gf_mul(q[3], X_BASE, Y_BASE);
    ed_scalarmult(p, q, s);
}

static void ed_modL(uint8_t r[32], int64_t x[64]) {
    for(int i = 63; i >= 32; i--) {
        int64_t carry = 0;
        for(int j = i - 32; j < i - 12; j++) {
            x[j] += carry - 16 * x[i] * L_ORDER[j - (i - 32)];
            carry = (x[j] + 128) >> 8;
            x[j] -= carry << 8;
        }
        x[i - 12] += carry;
        x[i] = 0;
    }
    int64_t carry = 0;
    for(int j = 0; j < 32; j++) {
        x[j] += carry - (x[31] >> 4) * L_ORDER[j];
        carry = x[j] >> 8;
        x[j] &= 255;
    }
    for(int j = 0; j < 32; j++) {
        x[j] -= carry * L_ORDER[j];
    }
    for(int i = 0; i < 32; i++) {
        x[i + 1] += x[i] >> 8;
        r[i] = (uint8_t)(x[i] & 255);
    }
}

static void ed_reduce(uint8_t r[64]) {
    int64_t x[64];
    for(int i = 0; i < 64; i++)
        x[i] = (int64_t)r[i];
    for(int i = 0; i < 64; i++)
        r[i] = 0;
    ed_modL(r, x);
}

static int ed_unpackneg(gf r[4], const uint8_t p[32]) {
    gf t, chk, num, den, den2, den4, den6;
    set25519(r[2], gf1);
    unpack25519(r[1], p);
    gf_sqr(num, r[1]);
    gf_mul(den, num, D);
    gf_sub(num, num, r[2]);
    gf_add(den, r[2], den);

    gf_sqr(den2, den);
    gf_sqr(den4, den2);
    gf_mul(den6, den4, den2);
    gf_mul(t, den6, num);
    gf_mul(t, t, den);

    pow2523(t, t);
    gf_mul(t, t, num);
    gf_mul(t, t, den);
    gf_mul(t, t, den);
    gf_mul(r[0], t, den);

    gf_sqr(chk, r[0]);
    gf_mul(chk, chk, den);
    if(neq25519(chk, num)) gf_mul(r[0], r[0], I_CONST);

    gf_sqr(chk, r[0]);
    gf_mul(chk, chk, den);
    if(neq25519(chk, num)) return -1;

    if(par25519(r[0]) == (uint8_t)(p[31] >> 7)) gf_sub(r[0], gf0, r[0]);

    gf_mul(r[3], r[0], r[1]);
    return 0;
}

void bc_ed25519_public_key(uint8_t pub[ED25519_PUBKEY_SIZE], const uint8_t seed[ED25519_SEED_SIZE]) {
    uint8_t d[64];
    gf p[4];
    bc_sha512(seed, 32, d);
    d[0] &= 248;
    d[31] = (uint8_t)((d[31] & 127) | 64);
    ed_scalarbase(p, d);
    ed_pack(pub, p);
}

void bc_ed25519_sign(
    uint8_t sig[ED25519_SIG_SIZE],
    const uint8_t* msg,
    size_t msg_len,
    const uint8_t seed[ED25519_SEED_SIZE],
    const uint8_t pub[ED25519_PUBKEY_SIZE]) {
    uint8_t d[64], r[64], h[64];
    int64_t x[64];
    gf p[4];

    bc_sha512(seed, 32, d);
    d[0] &= 248;
    d[31] = (uint8_t)((d[31] & 127) | 64);

    /* r = SHA512(d[32..63] || msg) mod L */
    BcSha512Ctx sha;
    bc_sha512_init(&sha);
    bc_sha512_update(&sha, d + 32, 32);
    if(msg_len > 0) bc_sha512_update(&sha, msg, msg_len);
    bc_sha512_final(&sha, r);
    ed_reduce(r);

    /* R = r * B */
    ed_scalarbase(p, r);
    ed_pack(sig, p);

    /* h = SHA512(R || pub || msg) mod L */
    bc_sha512_init(&sha);
    bc_sha512_update(&sha, sig, 32);
    bc_sha512_update(&sha, pub, 32);
    if(msg_len > 0) bc_sha512_update(&sha, msg, msg_len);
    bc_sha512_final(&sha, h);
    ed_reduce(h);

    /* S = (r + h * d[0..31]) mod L */
    for(int i = 0; i < 64; i++)
        x[i] = 0;
    for(int i = 0; i < 32; i++)
        x[i] = (int64_t)r[i];
    for(int i = 0; i < 32; i++) {
        for(int j = 0; j < 32; j++) {
            x[i + j] += (int64_t)h[i] * (int64_t)d[j];
        }
    }
    ed_modL(sig + 32, x);
}

bool bc_ed25519_verify(
    const uint8_t sig[ED25519_SIG_SIZE],
    const uint8_t* msg,
    size_t msg_len,
    const uint8_t pub[ED25519_PUBKEY_SIZE]) {
    /* Reject non-canonical S >= L (RFC 8032 strictness) */
    for(int i = 31; i >= 0; i--) {
        if(sig[32 + i] < L_ORDER[i]) break;
        if(sig[32 + i] > L_ORDER[i]) return false;
        if(i == 0) return false;
    }

    gf p[4], q[4];
    if(ed_unpackneg(q, pub) != 0) return false;

    uint8_t h[64];
    BcSha512Ctx sha;
    bc_sha512_init(&sha);
    bc_sha512_update(&sha, sig, 32);
    bc_sha512_update(&sha, pub, 32);
    if(msg_len > 0) bc_sha512_update(&sha, msg, msg_len);
    bc_sha512_final(&sha, h);
    ed_reduce(h);

    ed_scalarmult(p, q, h);
    ed_scalarbase(q, sig + 32);
    ed_add(p, q);

    uint8_t check[32];
    ed_pack(check, p);
    uint8_t diff = 0;
    for(int i = 0; i < 32; i++)
        diff |= (uint8_t)(check[i] ^ sig[i]);
    return diff == 0;
}
