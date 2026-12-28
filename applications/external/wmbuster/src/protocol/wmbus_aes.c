#include "wmbus_aes.h"
#include <string.h>

/* ---- AES-128 core (FIPS-197) ------------------------------------------ */

static const uint8_t k_sbox[256] = {
    0x63, 0x7c, 0x77, 0x7b, 0xf2, 0x6b, 0x6f, 0xc5, 0x30, 0x01, 0x67, 0x2b, 0xfe, 0xd7, 0xab, 0x76,
    0xca, 0x82, 0xc9, 0x7d, 0xfa, 0x59, 0x47, 0xf0, 0xad, 0xd4, 0xa2, 0xaf, 0x9c, 0xa4, 0x72, 0xc0,
    0xb7, 0xfd, 0x93, 0x26, 0x36, 0x3f, 0xf7, 0xcc, 0x34, 0xa5, 0xe5, 0xf1, 0x71, 0xd8, 0x31, 0x15,
    0x04, 0xc7, 0x23, 0xc3, 0x18, 0x96, 0x05, 0x9a, 0x07, 0x12, 0x80, 0xe2, 0xeb, 0x27, 0xb2, 0x75,
    0x09, 0x83, 0x2c, 0x1a, 0x1b, 0x6e, 0x5a, 0xa0, 0x52, 0x3b, 0xd6, 0xb3, 0x29, 0xe3, 0x2f, 0x84,
    0x53, 0xd1, 0x00, 0xed, 0x20, 0xfc, 0xb1, 0x5b, 0x6a, 0xcb, 0xbe, 0x39, 0x4a, 0x4c, 0x58, 0xcf,
    0xd0, 0xef, 0xaa, 0xfb, 0x43, 0x4d, 0x33, 0x85, 0x45, 0xf9, 0x02, 0x7f, 0x50, 0x3c, 0x9f, 0xa8,
    0x51, 0xa3, 0x40, 0x8f, 0x92, 0x9d, 0x38, 0xf5, 0xbc, 0xb6, 0xda, 0x21, 0x10, 0xff, 0xf3, 0xd2,
    0xcd, 0x0c, 0x13, 0xec, 0x5f, 0x97, 0x44, 0x17, 0xc4, 0xa7, 0x7e, 0x3d, 0x64, 0x5d, 0x19, 0x73,
    0x60, 0x81, 0x4f, 0xdc, 0x22, 0x2a, 0x90, 0x88, 0x46, 0xee, 0xb8, 0x14, 0xde, 0x5e, 0x0b, 0xdb,
    0xe0, 0x32, 0x3a, 0x0a, 0x49, 0x06, 0x24, 0x5c, 0xc2, 0xd3, 0xac, 0x62, 0x91, 0x95, 0xe4, 0x79,
    0xe7, 0xc8, 0x37, 0x6d, 0x8d, 0xd5, 0x4e, 0xa9, 0x6c, 0x56, 0xf4, 0xea, 0x65, 0x7a, 0xae, 0x08,
    0xba, 0x78, 0x25, 0x2e, 0x1c, 0xa6, 0xb4, 0xc6, 0xe8, 0xdd, 0x74, 0x1f, 0x4b, 0xbd, 0x8b, 0x8a,
    0x70, 0x3e, 0xb5, 0x66, 0x48, 0x03, 0xf6, 0x0e, 0x61, 0x35, 0x57, 0xb9, 0x86, 0xc1, 0x1d, 0x9e,
    0xe1, 0xf8, 0x98, 0x11, 0x69, 0xd9, 0x8e, 0x94, 0x9b, 0x1e, 0x87, 0xe9, 0xce, 0x55, 0x28, 0xdf,
    0x8c, 0xa1, 0x89, 0x0d, 0xbf, 0xe6, 0x42, 0x68, 0x41, 0x99, 0x2d, 0x0f, 0xb0, 0x54, 0xbb, 0x16,
};

static const uint8_t k_inv_sbox[256] = {
    0x52, 0x09, 0x6a, 0xd5, 0x30, 0x36, 0xa5, 0x38, 0xbf, 0x40, 0xa3, 0x9e, 0x81, 0xf3, 0xd7, 0xfb,
    0x7c, 0xe3, 0x39, 0x82, 0x9b, 0x2f, 0xff, 0x87, 0x34, 0x8e, 0x43, 0x44, 0xc4, 0xde, 0xe9, 0xcb,
    0x54, 0x7b, 0x94, 0x32, 0xa6, 0xc2, 0x23, 0x3d, 0xee, 0x4c, 0x95, 0x0b, 0x42, 0xfa, 0xc3, 0x4e,
    0x08, 0x2e, 0xa1, 0x66, 0x28, 0xd9, 0x24, 0xb2, 0x76, 0x5b, 0xa2, 0x49, 0x6d, 0x8b, 0xd1, 0x25,
    0x72, 0xf8, 0xf6, 0x64, 0x86, 0x68, 0x98, 0x16, 0xd4, 0xa4, 0x5c, 0xcc, 0x5d, 0x65, 0xb6, 0x92,
    0x6c, 0x70, 0x48, 0x50, 0xfd, 0xed, 0xb9, 0xda, 0x5e, 0x15, 0x46, 0x57, 0xa7, 0x8d, 0x9d, 0x84,
    0x90, 0xd8, 0xab, 0x00, 0x8c, 0xbc, 0xd3, 0x0a, 0xf7, 0xe4, 0x58, 0x05, 0xb8, 0xb3, 0x45, 0x06,
    0xd0, 0x2c, 0x1e, 0x8f, 0xca, 0x3f, 0x0f, 0x02, 0xc1, 0xaf, 0xbd, 0x03, 0x01, 0x13, 0x8a, 0x6b,
    0x3a, 0x91, 0x11, 0x41, 0x4f, 0x67, 0xdc, 0xea, 0x97, 0xf2, 0xcf, 0xce, 0xf0, 0xb4, 0xe6, 0x73,
    0x96, 0xac, 0x74, 0x22, 0xe7, 0xad, 0x35, 0x85, 0xe2, 0xf9, 0x37, 0xe8, 0x1c, 0x75, 0xdf, 0x6e,
    0x47, 0xf1, 0x1a, 0x71, 0x1d, 0x29, 0xc5, 0x89, 0x6f, 0xb7, 0x62, 0x0e, 0xaa, 0x18, 0xbe, 0x1b,
    0xfc, 0x56, 0x3e, 0x4b, 0xc6, 0xd2, 0x79, 0x20, 0x9a, 0xdb, 0xc0, 0xfe, 0x78, 0xcd, 0x5a, 0xf4,
    0x1f, 0xdd, 0xa8, 0x33, 0x88, 0x07, 0xc7, 0x31, 0xb1, 0x12, 0x10, 0x59, 0x27, 0x80, 0xec, 0x5f,
    0x60, 0x51, 0x7f, 0xa9, 0x19, 0xb5, 0x4a, 0x0d, 0x2d, 0xe5, 0x7a, 0x9f, 0x93, 0xc9, 0x9c, 0xef,
    0xa0, 0xe0, 0x3b, 0x4d, 0xae, 0x2a, 0xf5, 0xb0, 0xc8, 0xeb, 0xbb, 0x3c, 0x83, 0x53, 0x99, 0x61,
    0x17, 0x2b, 0x04, 0x7e, 0xba, 0x77, 0xd6, 0x26, 0xe1, 0x69, 0x14, 0x63, 0x55, 0x21, 0x0c, 0x7d,
};

/* 11 round keys x 16 bytes. */
static void key_expand(const uint8_t key[16], uint8_t rk[176]) {
    static const uint8_t rcon[10] = {0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80, 0x1b, 0x36};
    memcpy(rk, key, 16);
    for(int i = 16, r = 0; i < 176; i += 4) {
        uint8_t t[4] = {rk[i - 4], rk[i - 3], rk[i - 2], rk[i - 1]};
        if((i & 15) == 0) {
            uint8_t t0 = t[0];
            t[0] = (uint8_t)(k_sbox[t[1]] ^ rcon[r++]);
            t[1] = k_sbox[t[2]];
            t[2] = k_sbox[t[3]];
            t[3] = k_sbox[t0];
        }
        for(int j = 0; j < 4; j++)
            rk[i + j] = (uint8_t)(rk[i - 16 + j] ^ t[j]);
    }
}

static uint8_t xtime(uint8_t x) {
    return (uint8_t)((x << 1) ^ ((x & 0x80) ? 0x1b : 0x00));
}

static uint8_t gmul(uint8_t a, uint8_t b) {
    uint8_t p = 0;
    while(b) {
        if(b & 1) p ^= a;
        a = xtime(a);
        b >>= 1;
    }
    return p;
}

static void add_round_key(uint8_t s[16], const uint8_t* rk) {
    for(int i = 0; i < 16; i++)
        s[i] ^= rk[i];
}

/* State is column-major: s[4*c + r]. */
static void shift_rows(uint8_t s[16]) {
    uint8_t t;
    t = s[1];
    s[1] = s[5];
    s[5] = s[9];
    s[9] = s[13];
    s[13] = t;
    t = s[2];
    s[2] = s[10];
    s[10] = t;
    t = s[6];
    s[6] = s[14];
    s[14] = t;
    t = s[15];
    s[15] = s[11];
    s[11] = s[7];
    s[7] = s[3];
    s[3] = t;
}

static void inv_shift_rows(uint8_t s[16]) {
    uint8_t t;
    t = s[13];
    s[13] = s[9];
    s[9] = s[5];
    s[5] = s[1];
    s[1] = t;
    t = s[2];
    s[2] = s[10];
    s[10] = t;
    t = s[6];
    s[6] = s[14];
    s[14] = t;
    t = s[3];
    s[3] = s[7];
    s[7] = s[11];
    s[11] = s[15];
    s[15] = t;
}

static void mix_columns(uint8_t s[16]) {
    for(int c = 0; c < 4; c++) {
        uint8_t* p = &s[4 * c];
        uint8_t a0 = p[0], a1 = p[1], a2 = p[2], a3 = p[3];
        uint8_t all = (uint8_t)(a0 ^ a1 ^ a2 ^ a3);
        p[0] ^= (uint8_t)(all ^ xtime((uint8_t)(a0 ^ a1)));
        p[1] ^= (uint8_t)(all ^ xtime((uint8_t)(a1 ^ a2)));
        p[2] ^= (uint8_t)(all ^ xtime((uint8_t)(a2 ^ a3)));
        p[3] ^= (uint8_t)(all ^ xtime((uint8_t)(a3 ^ a0)));
    }
}

static void inv_mix_columns(uint8_t s[16]) {
    for(int c = 0; c < 4; c++) {
        uint8_t* p = &s[4 * c];
        uint8_t a0 = p[0], a1 = p[1], a2 = p[2], a3 = p[3];
        p[0] = (uint8_t)(gmul(a0, 14) ^ gmul(a1, 11) ^ gmul(a2, 13) ^ gmul(a3, 9));
        p[1] = (uint8_t)(gmul(a0, 9) ^ gmul(a1, 14) ^ gmul(a2, 11) ^ gmul(a3, 13));
        p[2] = (uint8_t)(gmul(a0, 13) ^ gmul(a1, 9) ^ gmul(a2, 14) ^ gmul(a3, 11));
        p[3] = (uint8_t)(gmul(a0, 11) ^ gmul(a1, 13) ^ gmul(a2, 9) ^ gmul(a3, 14));
    }
}

static void encrypt_rk(const uint8_t rk[176], const uint8_t in[16], uint8_t out[16]) {
    uint8_t s[16];
    memcpy(s, in, 16);
    add_round_key(s, rk);
    for(int round = 1; round <= 10; round++) {
        for(int i = 0; i < 16; i++)
            s[i] = k_sbox[s[i]];
        shift_rows(s);
        if(round != 10) mix_columns(s);
        add_round_key(s, rk + 16 * round);
    }
    memcpy(out, s, 16);
}

static void decrypt_rk(const uint8_t rk[176], const uint8_t in[16], uint8_t out[16]) {
    uint8_t s[16];
    memcpy(s, in, 16);
    add_round_key(s, rk + 160);
    for(int round = 9; round >= 0; round--) {
        inv_shift_rows(s);
        for(int i = 0; i < 16; i++)
            s[i] = k_inv_sbox[s[i]];
        add_round_key(s, rk + 16 * round);
        if(round != 0) inv_mix_columns(s);
    }
    memcpy(out, s, 16);
}

void wmbus_aes128_encrypt_block(const uint8_t key[16], const uint8_t in[16], uint8_t out[16]) {
    uint8_t rk[176];
    key_expand(key, rk);
    encrypt_rk(rk, in, out);
    memset(rk, 0, sizeof(rk));
}

void wmbus_aes128_decrypt_block(const uint8_t key[16], const uint8_t in[16], uint8_t out[16]) {
    uint8_t rk[176];
    key_expand(key, rk);
    decrypt_rk(rk, in, out);
    memset(rk, 0, sizeof(rk));
}

/* ---- wM-Bus modes ----------------------------------------------------- */

void wmbus_aes_build_iv5(const WmbusCryptoIvCtx* ctx, uint8_t iv[16]) {
    /* OMS Vol.2 §9.2.4 / EN 13757-7 mode 5:
     *   IV[0..1]   = M field little-endian
     *   IV[2..7]   = A field (ID4 + Ver + Type)
     *   IV[8..15]  = AccessNo, 8 times. */
    iv[0] = (uint8_t)(ctx->m_field & 0xFF);
    iv[1] = (uint8_t)((ctx->m_field >> 8) & 0xFF);
    memcpy(&iv[2], ctx->a_field, 6);
    for(int i = 8; i < 16; i++)
        iv[i] = ctx->access_no;
}

bool wmbus_aes_verify_2f2f(const uint8_t* p, size_t len) {
    return len >= 2 && p[0] == 0x2F && p[1] == 0x2F;
}

bool wmbus_aes_cbc_decrypt(
    const uint8_t key[16],
    const uint8_t iv[16],
    const uint8_t* in,
    size_t len,
    uint8_t* out) {
    if(!key || !iv || !in || !out || len == 0 || (len & 0x0F)) return false;
    uint8_t rk[176];
    key_expand(key, rk);
    uint8_t prev[16];
    memcpy(prev, iv, 16);
    for(size_t off = 0; off < len; off += 16) {
        uint8_t blk[16];
        decrypt_rk(rk, in + off, blk);
        for(int i = 0; i < 16; i++)
            out[off + i] = (uint8_t)(blk[i] ^ prev[i]);
        memcpy(prev, in + off, 16);
    }
    memset(rk, 0, sizeof(rk));
    return true;
}

void wmbus_aes_ctr_xor(
    const uint8_t key[16],
    const uint8_t iv[16],
    const uint8_t* in,
    size_t len,
    uint8_t* out) {
    uint8_t rk[176];
    key_expand(key, rk);
    uint8_t ctr[16];
    memcpy(ctr, iv, 16);
    for(size_t off = 0; off < len; off += 16) {
        uint8_t ks[16];
        encrypt_rk(rk, ctr, ks);
        size_t n = len - off < 16 ? len - off : 16;
        for(size_t i = 0; i < n; i++)
            out[off + i] = (uint8_t)(in[off + i] ^ ks[i]);
        for(int i = 15; i >= 0; i--) {
            if(++ctr[i] != 0) break;
        }
    }
    memset(rk, 0, sizeof(rk));
}

void wmbus_ell_build_iv(
    uint16_t m,
    const uint8_t a[6],
    uint8_t cc,
    const uint8_t sn[4],
    uint8_t iv[16]) {
    iv[0] = (uint8_t)(m & 0xFF);
    iv[1] = (uint8_t)(m >> 8);
    memcpy(&iv[2], a, 6);
    iv[8] = (uint8_t)(cc & ~0x12);
    memcpy(&iv[9], sn, 4);
    iv[13] = iv[14] = iv[15] = 0;
}

/* ---- AES-CMAC (RFC 4493) and the OMS mode 7 key derivation ------------- */

/* Shift a 16-byte block left by one bit; XOR Rb (0x87) into the last byte
 * when the top bit falls off (RFC 4493 §2.3, Generate_Subkey). */
static void cmac_dbl(const uint8_t in[16], uint8_t out[16]) {
    uint8_t carry = (uint8_t)(in[0] >> 7);
    for(int i = 0; i < 15; i++)
        out[i] = (uint8_t)((in[i] << 1) | (in[i + 1] >> 7));
    out[15] = (uint8_t)(in[15] << 1);
    if(carry) out[15] ^= 0x87;
}

void wmbus_aes_cmac(const uint8_t key[16], const uint8_t* msg, size_t len, uint8_t mac[16]) {
    uint8_t rk[176];
    key_expand(key, rk);

    uint8_t l[16] = {0}, k1[16], k2[16];
    encrypt_rk(rk, l, l);
    cmac_dbl(l, k1);
    cmac_dbl(k1, k2);

    /* All blocks but the last go through plain CBC-MAC. The last one is
     * XORed with K1 when complete, or padded 0x80 00.. and XORed with K2. */
    size_t nblocks = (len + 15) / 16;
    bool last_full = (len > 0) && (len % 16 == 0);
    if(nblocks == 0) nblocks = 1;

    uint8_t x[16] = {0};
    for(size_t b = 0; b + 1 < nblocks; b++) {
        for(int i = 0; i < 16; i++)
            x[i] ^= msg[b * 16 + i];
        encrypt_rk(rk, x, x);
    }
    uint8_t last[16] = {0};
    size_t rem = len - (nblocks - 1) * 16;
    if(rem) memcpy(last, msg + (nblocks - 1) * 16, rem);
    if(last_full) {
        for(int i = 0; i < 16; i++)
            last[i] ^= k1[i];
    } else {
        last[rem] = 0x80;
        for(int i = 0; i < 16; i++)
            last[i] ^= k2[i];
    }
    for(int i = 0; i < 16; i++)
        x[i] ^= last[i];
    encrypt_rk(rk, x, mac);

    memset(rk, 0, sizeof(rk));
    memset(l, 0, sizeof(l));
    memset(k1, 0, sizeof(k1));
    memset(k2, 0, sizeof(k2));
}

void wmbus_aes_kdf_oms(
    const uint8_t master[16],
    uint8_t dc,
    const uint8_t counter[4],
    const uint8_t id[4],
    uint8_t out[16]) {
    uint8_t in[16];
    in[0] = dc;
    memcpy(&in[1], counter, 4);
    memcpy(&in[5], id, 4);
    memset(&in[9], 0x07, 7);
    wmbus_aes_cmac(master, in, sizeof(in), out);
}
