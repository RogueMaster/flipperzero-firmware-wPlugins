// Minimal SHA-256 / HMAC-SHA256 / HKDF (RFC 5869). The Flipper SDK does not export
// mbedtls hashing to external apps, so this is self-contained.
#include "bambu_kdf.h"
#include <string.h>

typedef struct {
    uint32_t state[8];
    uint64_t length;
    uint8_t buffer[64];
    size_t buffer_len;
} Sha256;

static const uint32_t K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
};

#define ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

static void sha256_block(Sha256* s, const uint8_t* p) {
    uint32_t w[64];
    for(int i = 0; i < 16; i++) {
        w[i] = (uint32_t)p[i * 4] << 24 | (uint32_t)p[i * 4 + 1] << 16 |
               (uint32_t)p[i * 4 + 2] << 8 | (uint32_t)p[i * 4 + 3];
    }
    for(int i = 16; i < 64; i++) {
        uint32_t s0 = ROR(w[i - 15], 7) ^ ROR(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = ROR(w[i - 2], 17) ^ ROR(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = s->state[0], b = s->state[1], c = s->state[2], d = s->state[3];
    uint32_t e = s->state[4], f = s->state[5], g = s->state[6], h = s->state[7];
    for(int i = 0; i < 64; i++) {
        uint32_t t1 =
            h + (ROR(e, 6) ^ ROR(e, 11) ^ ROR(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + w[i];
        uint32_t t2 = (ROR(a, 2) ^ ROR(a, 13) ^ ROR(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
        h = g;
        g = f;
        f = e;
        e = d + t1;
        d = c;
        c = b;
        b = a;
        a = t1 + t2;
    }
    s->state[0] += a;
    s->state[1] += b;
    s->state[2] += c;
    s->state[3] += d;
    s->state[4] += e;
    s->state[5] += f;
    s->state[6] += g;
    s->state[7] += h;
}

static void sha256_init(Sha256* s) {
    static const uint32_t iv[8] = {
        0x6a09e667,
        0xbb67ae85,
        0x3c6ef372,
        0xa54ff53a,
        0x510e527f,
        0x9b05688c,
        0x1f83d9ab,
        0x5be0cd19,
    };
    memcpy(s->state, iv, sizeof(iv));
    s->length = 0;
    s->buffer_len = 0;
}

static void sha256_update(Sha256* s, const uint8_t* data, size_t len) {
    s->length += len;
    while(len--) {
        s->buffer[s->buffer_len++] = *data++;
        if(s->buffer_len == 64) {
            sha256_block(s, s->buffer);
            s->buffer_len = 0;
        }
    }
}

static void sha256_final(Sha256* s, uint8_t out[32]) {
    uint64_t bits = s->length * 8;
    uint8_t pad = 0x80;
    sha256_update(s, &pad, 1);
    pad = 0;
    while(s->buffer_len != 56)
        sha256_update(s, &pad, 1);
    uint8_t len_be[8];
    for(int i = 0; i < 8; i++)
        len_be[i] = (uint8_t)(bits >> (56 - i * 8));
    sha256_update(s, len_be, 8);
    for(int i = 0; i < 8; i++) {
        out[i * 4] = (uint8_t)(s->state[i] >> 24);
        out[i * 4 + 1] = (uint8_t)(s->state[i] >> 16);
        out[i * 4 + 2] = (uint8_t)(s->state[i] >> 8);
        out[i * 4 + 3] = (uint8_t)(s->state[i]);
    }
}

// HMAC-SHA256 over the concatenation of up to three message parts (keys here are <= 64 bytes).
static void hmac_sha256(
    const uint8_t* key,
    size_t key_len,
    const uint8_t* m1,
    size_t m1_len,
    const uint8_t* m2,
    size_t m2_len,
    const uint8_t* m3,
    size_t m3_len,
    uint8_t out[32]) {
    uint8_t pad[64];
    uint8_t inner[32];
    Sha256 s;

    memset(pad, 0x36, sizeof(pad));
    for(size_t i = 0; i < key_len; i++)
        pad[i] ^= key[i];
    sha256_init(&s);
    sha256_update(&s, pad, 64);
    if(m1_len) sha256_update(&s, m1, m1_len);
    if(m2_len) sha256_update(&s, m2, m2_len);
    if(m3_len) sha256_update(&s, m3, m3_len);
    sha256_final(&s, inner);

    memset(pad, 0x5c, sizeof(pad));
    for(size_t i = 0; i < key_len; i++)
        pad[i] ^= key[i];
    sha256_init(&s);
    sha256_update(&s, pad, 64);
    sha256_update(&s, inner, 32);
    sha256_final(&s, out);
}

static const uint8_t bambu_master_salt[16] = {
    0x9a,
    0x75,
    0x9c,
    0xf2,
    0xc4,
    0xf7,
    0xca,
    0xff,
    0x22,
    0x2c,
    0xb9,
    0x76,
    0x9b,
    0x41,
    0xbc,
    0x96,
};

static const uint8_t bambu_info[7] = {'R', 'F', 'I', 'D', '-', 'A', 0};

void bambu_derive_keys(
    const uint8_t* uid,
    size_t uid_len,
    uint8_t keys[BAMBU_SECTOR_COUNT][BAMBU_KEY_SIZE]) {
    uint8_t prk[32];
    hmac_sha256(bambu_master_salt, sizeof(bambu_master_salt), uid, uid_len, NULL, 0, NULL, 0, prk);

    uint8_t okm[BAMBU_SECTOR_COUNT * BAMBU_KEY_SIZE]; // 96 bytes = 3 SHA-256 blocks
    uint8_t t[32];
    size_t t_len = 0;
    for(uint8_t i = 1; (size_t)(i - 1) * 32 < sizeof(okm); i++) {
        hmac_sha256(prk, 32, t, t_len, bambu_info, sizeof(bambu_info), &i, 1, t);
        t_len = 32;
        size_t off = (size_t)(i - 1) * 32;
        size_t n = sizeof(okm) - off < 32 ? sizeof(okm) - off : 32;
        memcpy(okm + off, t, n);
    }
    memcpy(keys, okm, sizeof(okm));
}
