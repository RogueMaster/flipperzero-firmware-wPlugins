#include "crypto.h"

#include <stdbool.h>
#include <string.h>

static const uint32_t K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4,
    0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe,
    0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f,
    0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7,
    0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc,
    0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b,
    0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116,
    0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7,
    0xc67178f2};

static uint32_t ror(uint32_t x, int n) {
    return x >> n | x << (32 - n);
}

static void sha256_block(uint32_t h[8], const uint8_t* p) {
    uint32_t w[64], s[8];
    for(int i = 0; i < 16; i++)
        w[i] = (uint32_t)p[4 * i] << 24 | (uint32_t)p[4 * i + 1] << 16 |
               (uint32_t)p[4 * i + 2] << 8 | p[4 * i + 3];
    for(int i = 16; i < 64; i++)
        w[i] = w[i - 16] + w[i - 7] + (ror(w[i - 15], 7) ^ ror(w[i - 15], 18) ^ w[i - 15] >> 3) +
               (ror(w[i - 2], 17) ^ ror(w[i - 2], 19) ^ w[i - 2] >> 10);
    memcpy(s, h, sizeof(s));
    for(int i = 0; i < 64; i++) {
        uint32_t t1 = s[7] + (ror(s[4], 6) ^ ror(s[4], 11) ^ ror(s[4], 25)) +
                      ((s[4] & s[5]) ^ (~s[4] & s[6])) + K[i] + w[i];
        uint32_t t2 = (ror(s[0], 2) ^ ror(s[0], 13) ^ ror(s[0], 22)) +
                      ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
        memmove(s + 1, s, 7 * sizeof(uint32_t));
        s[4] += t1;
        s[0] = t1 + t2;
    }
    for(int i = 0; i < 8; i++)
        h[i] += s[i];
}

/* Hash of an optional 64-byte prefix block followed by data. */
static void sha256_two(const uint8_t* prefix, const uint8_t* data, size_t len, uint8_t out[32]) {
    uint32_t h[8] = {
        0x6a09e667,
        0xbb67ae85,
        0x3c6ef372,
        0xa54ff53a,
        0x510e527f,
        0x9b05688c,
        0x1f83d9ab,
        0x5be0cd19};
    uint8_t block[64];
    uint64_t bits = (uint64_t)(len + (prefix ? 64 : 0)) * 8;
    if(prefix) sha256_block(h, prefix);
    for(; len >= 64; len -= 64, data += 64)
        sha256_block(h, data);
    memset(block, 0, sizeof(block));
    if(len) memcpy(block, data, len);
    block[len] = 0x80;
    if(len >= 56) {
        sha256_block(h, block);
        memset(block, 0, sizeof(block));
    }
    for(int i = 0; i < 8; i++)
        block[63 - i] = (uint8_t)(bits >> (8 * i));
    sha256_block(h, block);
    for(int i = 0; i < 32; i++)
        out[i] = (uint8_t)(h[i / 4] >> (24 - 8 * (i % 4)));
}

void sha256(const uint8_t* data, size_t len, uint8_t out[32]) {
    sha256_two(NULL, data, len, out);
}

void hmac_sha256(
    const uint8_t* key,
    size_t key_len,
    const uint8_t* data,
    size_t len,
    uint8_t out[32]) {
    uint8_t pad[64], inner[32];
    for(size_t i = 0; i < 64; i++)
        pad[i] = 0x36 ^ (i < key_len ? key[i] : 0);
    sha256_two(pad, data, len, inner);
    for(size_t i = 0; i < 64; i++)
        pad[i] ^= 0x36 ^ 0x5c;
    sha256_two(pad, inner, 32, out);
}

static uint8_t mul(uint8_t a, uint8_t b) { /* GF(2^8) */
    uint8_t r = 0;
    for(; b; b >>= 1) {
        if(b & 1) r ^= a;
        a = (uint8_t)(a << 1) ^ (a & 0x80 ? 0x1b : 0);
    }
    return r;
}

static uint8_t sbox[256], inv_sbox[256];

static void aes_tables(void) {
    static bool ready;
    if(ready) return;
    uint8_t p = 1, q = 1;
    do { /* p runs over all non-zero values, q is its inverse */
        p = p ^ (uint8_t)(p << 1) ^ (p & 0x80 ? 0x1b : 0);
        q ^= q << 1;
        q ^= q << 2;
        q ^= q << 4;
        if(q & 0x80) q ^= 0x09;
        uint8_t x = q;
        for(int i = 1; i < 5; i++)
            x ^= (uint8_t)(q << i | q >> (8 - i));
        sbox[p] = x ^ 0x63;
    } while(p != 1);
    sbox[0] = 0x63;
    for(int i = 0; i < 256; i++)
        inv_sbox[sbox[i]] = i;
    ready = true;
}

void aes128_decrypt(const uint8_t key[16], uint8_t* data, size_t len) {
    uint8_t rk[176], rcon = 1;
    aes_tables();
    memcpy(rk, key, 16);
    for(int i = 16; i < 176; i += 4) {
        uint8_t t[4];
        memcpy(t, rk + i - 4, 4);
        if(i % 16 == 0) {
            uint8_t first = t[0];
            t[0] = sbox[t[1]] ^ rcon;
            t[1] = sbox[t[2]];
            t[2] = sbox[t[3]];
            t[3] = sbox[first];
            rcon = mul(rcon, 2);
        }
        for(int j = 0; j < 4; j++)
            rk[i + j] = rk[i - 16 + j] ^ t[j];
    }
    for(; len >= 16; len -= 16, data += 16) {
        for(int i = 0; i < 16; i++)
            data[i] ^= rk[160 + i];
        for(int round = 9; round >= 0; round--) {
            uint8_t s[16];
            for(int i = 0; i < 16; i++) /* inverse ShiftRows and SubBytes */
                s[(i + 4 * (i % 4)) % 16] = inv_sbox[data[i]];
            for(int i = 0; i < 16; i++)
                s[i] ^= rk[16 * round + i];
            for(int c = 0; c < 16; c += 4) {
                for(int r = 0; r < 4; r++) {
                    data[c + r] = round == 0 ?
                                      s[c + r] :
                                      mul(s[c + r], 14) ^ mul(s[c + (r + 1) % 4], 11) ^
                                          mul(s[c + (r + 2) % 4], 13) ^ mul(s[c + (r + 3) % 4], 9);
                }
            }
        }
    }
}
