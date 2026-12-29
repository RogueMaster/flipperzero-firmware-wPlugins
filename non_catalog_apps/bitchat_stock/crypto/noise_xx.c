#include "noise_xx.h"

#include <string.h>

/* =========================================================================
 * Secure zeroize helper
 * ========================================================================= */

static void secure_zero(void* p, size_t n) {
    volatile uint8_t* vp = (volatile uint8_t*)p;
    while(n--)
        *vp++ = 0;
}

static inline uint32_t load32_le(const uint8_t* p) {
    return ((uint32_t)p[0]) | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static inline void store32_le(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)((v >> 8) & 0xFFU);
    p[2] = (uint8_t)((v >> 16) & 0xFFU);
    p[3] = (uint8_t)((v >> 24) & 0xFFU);
}

static inline void store64_le(uint8_t* p, uint64_t v) {
    store32_le(p, (uint32_t)(v & 0xFFFFFFFFULL));
    store32_le(p + 4, (uint32_t)(v >> 32));
}

static inline uint32_t rotl32(uint32_t v, unsigned n) {
    return (v << n) | (v >> (32U - n));
}

/* =========================================================================
 * ChaCha20 (RFC 8439)
 * ========================================================================= */

#define CHACHA_QR(a, b, c, d)        \
    do {                             \
        (a) += (b);                  \
        (d) = rotl32((d) ^ (a), 16); \
        (c) += (d);                  \
        (b) = rotl32((b) ^ (c), 12); \
        (a) += (b);                  \
        (d) = rotl32((d) ^ (a), 8);  \
        (c) += (d);                  \
        (b) = rotl32((b) ^ (c), 7);  \
    } while(0)

static void chacha20_block(
    const uint8_t key[32],
    uint32_t counter,
    const uint8_t nonce[12],
    uint8_t out[64]) {
    uint32_t state[16];
    state[0] = 0x61707865U;
    state[1] = 0x3320646eU;
    state[2] = 0x79622d32U;
    state[3] = 0x6b206574U;
    for(size_t i = 0; i < 8; i++) {
        state[4 + i] = load32_le(key + i * 4);
    }
    state[12] = counter;
    state[13] = load32_le(nonce);
    state[14] = load32_le(nonce + 4);
    state[15] = load32_le(nonce + 8);

    uint32_t x[16];
    memcpy(x, state, sizeof(x));

    for(int i = 0; i < 10; i++) {
        CHACHA_QR(x[0], x[4], x[8], x[12]);
        CHACHA_QR(x[1], x[5], x[9], x[13]);
        CHACHA_QR(x[2], x[6], x[10], x[14]);
        CHACHA_QR(x[3], x[7], x[11], x[15]);
        CHACHA_QR(x[0], x[5], x[10], x[15]);
        CHACHA_QR(x[1], x[6], x[11], x[12]);
        CHACHA_QR(x[2], x[7], x[8], x[13]);
        CHACHA_QR(x[3], x[4], x[9], x[14]);
    }

    for(size_t i = 0; i < 16; i++) {
        store32_le(out + i * 4, x[i] + state[i]);
    }
    secure_zero(x, sizeof(x));
    secure_zero(state, sizeof(state));
}

static void chacha20_xor(
    const uint8_t key[32],
    uint32_t counter,
    const uint8_t nonce[12],
    const uint8_t* in,
    uint8_t* out,
    size_t len) {
    uint8_t block[64];
    size_t pos = 0;
    while(pos < len) {
        chacha20_block(key, counter++, nonce, block);
        size_t take = len - pos;
        if(take > 64) take = 64;
        for(size_t i = 0; i < take; i++) {
            out[pos + i] = in[pos + i] ^ block[i];
        }
        pos += take;
    }
    secure_zero(block, sizeof(block));
}

/* =========================================================================
 * Poly1305 (RFC 8439, 26-bit limb arithmetic, portable 32/64-bit)
 * ========================================================================= */

typedef struct {
    uint32_t r[5];
    uint32_t h[5];
    uint32_t pad[4];
    uint8_t buf[16];
    size_t leftover;
} Poly1305Ctx;

static void poly1305_init(Poly1305Ctx* st, const uint8_t key[32]) {
    st->r[0] = (load32_le(key + 0)) & 0x3ffffffU;
    st->r[1] = (load32_le(key + 3) >> 2) & 0x3ffff03U;
    st->r[2] = (load32_le(key + 6) >> 4) & 0x3ffc0ffU;
    st->r[3] = (load32_le(key + 9) >> 6) & 0x3f03fffU;
    st->r[4] = (load32_le(key + 12) >> 8) & 0x00fffffU;

    st->h[0] = 0;
    st->h[1] = 0;
    st->h[2] = 0;
    st->h[3] = 0;
    st->h[4] = 0;

    st->pad[0] = load32_le(key + 16);
    st->pad[1] = load32_le(key + 20);
    st->pad[2] = load32_le(key + 24);
    st->pad[3] = load32_le(key + 28);
    st->leftover = 0;
}

static void poly1305_blocks(Poly1305Ctx* st, const uint8_t* m, size_t bytes, bool is_final) {
    uint32_t hibit = is_final ? 0U : (1U << 24);
    uint32_t r0 = st->r[0], r1 = st->r[1], r2 = st->r[2], r3 = st->r[3], r4 = st->r[4];
    uint32_t s1 = r1 * 5U, s2 = r2 * 5U, s3 = r3 * 5U, s4 = r4 * 5U;
    uint32_t h0 = st->h[0], h1 = st->h[1], h2 = st->h[2], h3 = st->h[3], h4 = st->h[4];

    while(bytes >= 16) {
        h0 += (load32_le(m + 0)) & 0x3ffffffU;
        h1 += (load32_le(m + 3) >> 2) & 0x3ffffffU;
        h2 += (load32_le(m + 6) >> 4) & 0x3ffffffU;
        h3 += (load32_le(m + 9) >> 6) & 0x3ffffffU;
        h4 += (load32_le(m + 12) >> 8) | hibit;

        uint64_t d0 = ((uint64_t)h0 * r0) + ((uint64_t)h1 * s4) + ((uint64_t)h2 * s3) +
                      ((uint64_t)h3 * s2) + ((uint64_t)h4 * s1);
        uint64_t d1 = ((uint64_t)h0 * r1) + ((uint64_t)h1 * r0) + ((uint64_t)h2 * s4) +
                      ((uint64_t)h3 * s3) + ((uint64_t)h4 * s2);
        uint64_t d2 = ((uint64_t)h0 * r2) + ((uint64_t)h1 * r1) + ((uint64_t)h2 * r0) +
                      ((uint64_t)h3 * s4) + ((uint64_t)h4 * s3);
        uint64_t d3 = ((uint64_t)h0 * r3) + ((uint64_t)h1 * r2) + ((uint64_t)h2 * r1) +
                      ((uint64_t)h3 * r0) + ((uint64_t)h4 * s4);
        uint64_t d4 = ((uint64_t)h0 * r4) + ((uint64_t)h1 * r3) + ((uint64_t)h2 * r2) +
                      ((uint64_t)h3 * r1) + ((uint64_t)h4 * r0);

        uint32_t c = (uint32_t)(d0 >> 26);
        h0 = (uint32_t)d0 & 0x3ffffffU;
        d1 += c;
        c = (uint32_t)(d1 >> 26);
        h1 = (uint32_t)d1 & 0x3ffffffU;
        d2 += c;
        c = (uint32_t)(d2 >> 26);
        h2 = (uint32_t)d2 & 0x3ffffffU;
        d3 += c;
        c = (uint32_t)(d3 >> 26);
        h3 = (uint32_t)d3 & 0x3ffffffU;
        d4 += c;
        c = (uint32_t)(d4 >> 26);
        h4 = (uint32_t)d4 & 0x3ffffffU;
        h0 += c * 5U;
        c = h0 >> 26;
        h0 &= 0x3ffffffU;
        h1 += c;

        m += 16;
        bytes -= 16;
    }

    st->h[0] = h0;
    st->h[1] = h1;
    st->h[2] = h2;
    st->h[3] = h3;
    st->h[4] = h4;
}

static void poly1305_update(Poly1305Ctx* st, const uint8_t* m, size_t bytes) {
    if(!m || bytes == 0) return;
    if(st->leftover > 0) {
        size_t want = 16 - st->leftover;
        if(want > bytes) want = bytes;
        memcpy(st->buf + st->leftover, m, want);
        st->leftover += want;
        m += want;
        bytes -= want;
        if(st->leftover < 16) return;
        poly1305_blocks(st, st->buf, 16, false);
        st->leftover = 0;
    }
    if(bytes >= 16) {
        size_t want = bytes & ~(size_t)15;
        poly1305_blocks(st, m, want, false);
        m += want;
        bytes -= want;
    }
    if(bytes > 0) {
        memcpy(st->buf, m, bytes);
        st->leftover = bytes;
    }
}

static void poly1305_finish(Poly1305Ctx* st, uint8_t mac[16]) {
    if(st->leftover > 0) {
        size_t i = st->leftover;
        st->buf[i++] = 1;
        while(i < 16)
            st->buf[i++] = 0;
        poly1305_blocks(st, st->buf, 16, true);
    }

    uint32_t h0 = st->h[0], h1 = st->h[1], h2 = st->h[2], h3 = st->h[3], h4 = st->h[4];
    uint32_t c = h1 >> 26;
    h1 &= 0x3ffffffU;
    h2 += c;
    c = h2 >> 26;
    h2 &= 0x3ffffffU;
    h3 += c;
    c = h3 >> 26;
    h3 &= 0x3ffffffU;
    h4 += c;
    c = h4 >> 26;
    h4 &= 0x3ffffffU;
    h0 += c * 5U;
    c = h0 >> 26;
    h0 &= 0x3ffffffU;
    h1 += c;

    uint32_t g0 = h0 + 5U;
    c = g0 >> 26;
    g0 &= 0x3ffffffU;
    uint32_t g1 = h1 + c;
    c = g1 >> 26;
    g1 &= 0x3ffffffU;
    uint32_t g2 = h2 + c;
    c = g2 >> 26;
    g2 &= 0x3ffffffU;
    uint32_t g3 = h3 + c;
    c = g3 >> 26;
    g3 &= 0x3ffffffU;
    uint32_t g4 = h4 + c - (1U << 26);

    uint32_t mask = (g4 >> 31) - 1U;
    g0 &= mask;
    g1 &= mask;
    g2 &= mask;
    g3 &= mask;
    g4 &= mask;
    mask = ~mask;
    h0 = (h0 & mask) | g0;
    h1 = (h1 & mask) | g1;
    h2 = (h2 & mask) | g2;
    h3 = (h3 & mask) | g3;
    h4 = (h4 & mask) | g4;

    h0 = ((h0) | (h1 << 26)) & 0xffffffffU;
    h1 = ((h1 >> 6) | (h2 << 20)) & 0xffffffffU;
    h2 = ((h2 >> 12) | (h3 << 14)) & 0xffffffffU;
    h3 = ((h3 >> 18) | (h4 << 8)) & 0xffffffffU;

    uint64_t f = (uint64_t)h0 + st->pad[0];
    h0 = (uint32_t)f;
    f = (uint64_t)h1 + st->pad[1] + (f >> 32);
    h1 = (uint32_t)f;
    f = (uint64_t)h2 + st->pad[2] + (f >> 32);
    h2 = (uint32_t)f;
    f = (uint64_t)h3 + st->pad[3] + (f >> 32);
    h3 = (uint32_t)f;

    store32_le(mac + 0, h0);
    store32_le(mac + 4, h1);
    store32_le(mac + 8, h2);
    store32_le(mac + 12, h3);
    secure_zero(st, sizeof(*st));
}

static void aead_compute_tag(
    const uint8_t key[32],
    const uint8_t nonce[12],
    const uint8_t* aad,
    size_t aad_len,
    const uint8_t* ct,
    size_t ct_len,
    uint8_t tag[16]) {
    static const uint8_t zeros[16] = {0};
    uint8_t ot_block[64];
    chacha20_block(key, 0, nonce, ot_block);

    Poly1305Ctx p;
    poly1305_init(&p, ot_block);
    secure_zero(ot_block, sizeof(ot_block));

    if(aad && aad_len > 0) {
        poly1305_update(&p, aad, aad_len);
        if((aad_len & 15U) != 0) poly1305_update(&p, zeros, 16U - (aad_len & 15U));
    }
    if(ct && ct_len > 0) {
        poly1305_update(&p, ct, ct_len);
        if((ct_len & 15U) != 0) poly1305_update(&p, zeros, 16U - (ct_len & 15U));
    }
    uint8_t lens[16];
    store64_le(lens, (uint64_t)aad_len);
    store64_le(lens + 8, (uint64_t)ct_len);
    poly1305_update(&p, lens, 16);
    poly1305_finish(&p, tag);
}

void bc_chacha20_poly1305_encrypt(
    const uint8_t key[BC_CHACHA_KEY_SIZE],
    const uint8_t nonce[BC_CHACHA_NONCE_SIZE],
    const uint8_t* aad,
    size_t aad_len,
    const uint8_t* pt,
    size_t pt_len,
    uint8_t* ct_out,
    uint8_t tag_out[BC_POLY1305_TAG_SIZE]) {
    if(pt_len > 0 && pt && ct_out) {
        chacha20_xor(key, 1, nonce, pt, ct_out, pt_len);
    }
    aead_compute_tag(key, nonce, aad, aad_len, ct_out, pt_len, tag_out);
}

bool bc_chacha20_poly1305_decrypt(
    const uint8_t key[BC_CHACHA_KEY_SIZE],
    const uint8_t nonce[BC_CHACHA_NONCE_SIZE],
    const uint8_t* aad,
    size_t aad_len,
    const uint8_t* ct,
    size_t ct_len,
    const uint8_t tag[BC_POLY1305_TAG_SIZE],
    uint8_t* pt_out) {
    uint8_t expected[BC_POLY1305_TAG_SIZE];
    aead_compute_tag(key, nonce, aad, aad_len, ct, ct_len, expected);

    uint8_t diff = 0;
    for(size_t i = 0; i < BC_POLY1305_TAG_SIZE; i++) {
        diff |= (uint8_t)(expected[i] ^ tag[i]);
    }
    secure_zero(expected, sizeof(expected));
    if(diff != 0) {
        if(pt_out && ct_len > 0) secure_zero(pt_out, ct_len);
        return false;
    }

    if(ct_len > 0 && ct && pt_out) {
        chacha20_xor(key, 1, nonce, ct, pt_out, ct_len);
    }
    return true;
}

/* =========================================================================
 * Noise_XX_25519_ChaChaPoly_SHA256
 * ========================================================================= */

static void make_noise_nonce(uint64_t n, uint8_t out[12]) {
    out[0] = 0;
    out[1] = 0;
    out[2] = 0;
    out[3] = 0;
    store64_le(out + 4, n);
}

void bc_noise_cipher_init(
    BcNoiseCipher* c,
    const uint8_t key[BC_CHACHA_KEY_SIZE],
    bool use_extracted_nonce) {
    memset(c, 0, sizeof(*c));
    memcpy(c->key, key, BC_CHACHA_KEY_SIZE);
    c->has_key = true;
    c->use_extracted_nonce = use_extracted_nonce;
}

void bc_noise_cipher_clear(BcNoiseCipher* c) {
    if(c) secure_zero(c, sizeof(*c));
}

static bool replay_is_valid(const BcNoiseCipher* c, uint64_t rx_nonce) {
    if(c->highest_rx_nonce >= BC_NOISE_REPLAY_WINDOW &&
       rx_nonce <= c->highest_rx_nonce - BC_NOISE_REPLAY_WINDOW) {
        return false;
    }
    if(rx_nonce > c->highest_rx_nonce) {
        return true;
    }
    size_t word_idx = (size_t)((rx_nonce >> 6) & (BC_NOISE_REPLAY_WORDS - 1U));
    uint64_t mask = 1ULL << (rx_nonce & 63U);
    return (c->replay_ring[word_idx] & mask) == 0;
}

static void replay_mark_seen(BcNoiseCipher* c, uint64_t rx_nonce) {
    if(rx_nonce > c->highest_rx_nonce) {
        uint64_t old_w = c->highest_rx_nonce >> 6;
        uint64_t new_w = rx_nonce >> 6;
        uint64_t delta = new_w - old_w;
        if(delta >= BC_NOISE_REPLAY_WORDS) {
            memset(c->replay_ring, 0, sizeof(c->replay_ring));
        } else if(delta > 0) {
            for(uint64_t w = old_w + 1; w <= new_w; w++) {
                c->replay_ring[(size_t)(w & (BC_NOISE_REPLAY_WORDS - 1U))] = 0;
            }
        }
        c->highest_rx_nonce = rx_nonce;
        size_t slot = (size_t)(new_w & (BC_NOISE_REPLAY_WORDS - 1U));
        c->replay_ring[slot] |= (1ULL << (rx_nonce & 63U));
    } else {
        if(c->highest_rx_nonce >= BC_NOISE_REPLAY_WINDOW &&
           rx_nonce <= c->highest_rx_nonce - BC_NOISE_REPLAY_WINDOW) {
            return;
        }
        size_t slot = (size_t)((rx_nonce >> 6) & (BC_NOISE_REPLAY_WORDS - 1U));
        c->replay_ring[slot] |= (1ULL << (rx_nonce & 63U));
    }
}

bool bc_noise_cipher_encrypt(
    BcNoiseCipher* c,
    const uint8_t* aad,
    size_t aad_len,
    const uint8_t* pt,
    size_t pt_len,
    uint8_t* out,
    size_t out_cap,
    size_t* out_len) {
    if(!c || !c->has_key || !out || !out_len) return false;
    if(c->use_extracted_nonce && c->nonce >= 0xFFFFFFFFULL) return false;

    size_t prefix = c->use_extracted_nonce ? BC_NOISE_EXTRACTED_NONCE_SIZE : 0;
    size_t total = prefix + pt_len + BC_POLY1305_TAG_SIZE;
    if(total > out_cap) return false;

    uint64_t cur_n = c->nonce;
    uint8_t nonce12[12];
    make_noise_nonce(cur_n, nonce12);

    if(c->use_extracted_nonce) {
        out[0] = (uint8_t)((cur_n >> 24) & 0xFFU);
        out[1] = (uint8_t)((cur_n >> 16) & 0xFFU);
        out[2] = (uint8_t)((cur_n >> 8) & 0xFFU);
        out[3] = (uint8_t)(cur_n & 0xFFU);
    }

    bc_chacha20_poly1305_encrypt(
        c->key, nonce12, aad, aad_len, pt, pt_len, out + prefix, out + prefix + pt_len);
    c->nonce++;
    *out_len = total;
    return true;
}

bool bc_noise_cipher_decrypt(
    BcNoiseCipher* c,
    const uint8_t* aad,
    size_t aad_len,
    const uint8_t* in,
    size_t in_len,
    uint8_t* out,
    size_t out_cap,
    size_t* out_len) {
    if(!c || !c->has_key || !in || !out_len) return false;

    uint64_t dec_nonce = c->nonce;
    const uint8_t* ct_ptr = in;
    size_t rem_len = in_len;

    if(c->use_extracted_nonce) {
        if(in_len < BC_NOISE_EXTRACTED_NONCE_SIZE + BC_POLY1305_TAG_SIZE) return false;
        dec_nonce = ((uint64_t)in[0] << 24) | ((uint64_t)in[1] << 16) | ((uint64_t)in[2] << 8) |
                    ((uint64_t)in[3]);
        if(!replay_is_valid(c, dec_nonce)) return false;
        ct_ptr = in + BC_NOISE_EXTRACTED_NONCE_SIZE;
        rem_len = in_len - BC_NOISE_EXTRACTED_NONCE_SIZE;
    } else {
        if(in_len < BC_POLY1305_TAG_SIZE) return false;
    }

    size_t pt_len = rem_len - BC_POLY1305_TAG_SIZE;
    if(pt_len > out_cap) return false;

    uint8_t nonce12[12];
    make_noise_nonce(dec_nonce, nonce12);

    if(!bc_chacha20_poly1305_decrypt(
           c->key, nonce12, aad, aad_len, ct_ptr, pt_len, ct_ptr + pt_len, out)) {
        return false;
    }

    if(c->use_extracted_nonce) {
        replay_mark_seen(c, dec_nonce);
    } else {
        c->nonce++;
    }
    *out_len = pt_len;
    return true;
}

static void hs_mix_hash(BcNoiseHandshake* hs, const uint8_t* data, size_t len) {
    BcSha256Ctx ctx;
    bc_sha256_init(&ctx);
    bc_sha256_update(&ctx, hs->h, SHA256_DIGEST_SIZE);
    if(data && len > 0) bc_sha256_update(&ctx, data, len);
    bc_sha256_final(&ctx, hs->h);
}

static void hs_hkdf2(
    const uint8_t ck[32],
    const uint8_t* ikm,
    size_t ikm_len,
    uint8_t out1[32],
    uint8_t out2[32]) {
    uint8_t temp_k[32];
    bc_hmac_sha256(ck, 32, ikm, ikm_len, temp_k);

    uint8_t b1 = 0x01;
    bc_hmac_sha256(temp_k, 32, &b1, 1, out1);

    uint8_t in2[33];
    memcpy(in2, out1, 32);
    in2[32] = 0x02;
    bc_hmac_sha256(temp_k, 32, in2, sizeof(in2), out2);

    secure_zero(temp_k, sizeof(temp_k));
    secure_zero(in2, sizeof(in2));
}

static void hs_mix_key(BcNoiseHandshake* hs, const uint8_t* ikm, size_t ikm_len) {
    uint8_t new_ck[32];
    uint8_t temp_k[32];
    hs_hkdf2(hs->ck, ikm, ikm_len, new_ck, temp_k);
    memcpy(hs->ck, new_ck, 32);
    bc_noise_cipher_init(&hs->cipher, temp_k, false);
    secure_zero(new_ck, sizeof(new_ck));
    secure_zero(temp_k, sizeof(temp_k));
}

static bool hs_encrypt_and_hash(
    BcNoiseHandshake* hs,
    const uint8_t* pt,
    size_t pt_len,
    uint8_t* out,
    size_t out_cap,
    size_t* out_len) {
    if(hs->cipher.has_key) {
        if(!bc_noise_cipher_encrypt(
               &hs->cipher, hs->h, SHA256_DIGEST_SIZE, pt, pt_len, out, out_cap, out_len)) {
            return false;
        }
        hs_mix_hash(hs, out, *out_len);
    } else {
        if(pt_len > out_cap) return false;
        if(pt_len > 0 && pt) memcpy(out, pt, pt_len);
        *out_len = pt_len;
        hs_mix_hash(hs, out, pt_len);
    }
    return true;
}

static bool hs_decrypt_and_hash(
    BcNoiseHandshake* hs,
    const uint8_t* in,
    size_t in_len,
    uint8_t* out,
    size_t out_cap,
    size_t* out_len) {
    if(hs->cipher.has_key) {
        if(!bc_noise_cipher_decrypt(
               &hs->cipher, hs->h, SHA256_DIGEST_SIZE, in, in_len, out, out_cap, out_len)) {
            return false;
        }
        hs_mix_hash(hs, in, in_len);
    } else {
        if(in_len > out_cap) return false;
        if(in_len > 0 && out) memcpy(out, in, in_len);
        *out_len = in_len;
        hs_mix_hash(hs, in, in_len);
    }
    return true;
}

void bc_noise_hs_init(
    BcNoiseHandshake* hs,
    BcNoiseRole role,
    const uint8_t local_s_priv[X25519_KEY_SIZE],
    const uint8_t local_s_pub[X25519_KEY_SIZE]) {
    /* "Noise_XX_25519_ChaChaPoly_SHA256" is exactly 32 bytes */
    static const uint8_t k_proto_name[32] = "Noise_XX_25519_ChaChaPoly_SHA256";
    memset(hs, 0, sizeof(*hs));
    hs->role = role;
    hs->step = 0;
    memcpy(hs->h, k_proto_name, 32);
    memcpy(hs->ck, k_proto_name, 32);
    /* Empty prologue: mixHash("") */
    hs_mix_hash(hs, NULL, 0);
    memcpy(hs->s_priv, local_s_priv, X25519_KEY_SIZE);
    memcpy(hs->s_pub, local_s_pub, X25519_KEY_SIZE);
}

void bc_noise_hs_clear(BcNoiseHandshake* hs) {
    if(hs) secure_zero(hs, sizeof(*hs));
}

bool bc_noise_hs_write_msg(
    BcNoiseHandshake* hs,
    const uint8_t e_priv_rng[X25519_KEY_SIZE],
    const uint8_t* payload,
    size_t payload_len,
    uint8_t* out,
    size_t out_cap,
    size_t* out_len) {
    if(!hs || !out || !out_len) return false;
    size_t pos = 0;
    uint8_t dh[X25519_KEY_SIZE];

    if(hs->step == 0 && hs->role == BcNoiseRoleInitiator) {
        /* -> e */
        if(!e_priv_rng || out_cap < X25519_KEY_SIZE) return false;
        memcpy(hs->e_priv, e_priv_rng, X25519_KEY_SIZE);
        bc_x25519_public_key(hs->e_pub, hs->e_priv);
        hs->has_e = true;
        memcpy(out + pos, hs->e_pub, X25519_KEY_SIZE);
        hs_mix_hash(hs, hs->e_pub, X25519_KEY_SIZE);
        pos += X25519_KEY_SIZE;

        size_t p_out = 0;
        if(!hs_encrypt_and_hash(hs, payload, payload_len, out + pos, out_cap - pos, &p_out)) {
            return false;
        }
        pos += p_out;
        hs->step = 1;
        *out_len = pos;
        return true;
    }

    if(hs->step == 1 && hs->role == BcNoiseRoleResponder) {
        /* <- e, ee, s, es */
        if(!e_priv_rng || !hs->has_re || out_cap < X25519_KEY_SIZE) return false;
        memcpy(hs->e_priv, e_priv_rng, X25519_KEY_SIZE);
        bc_x25519_public_key(hs->e_pub, hs->e_priv);
        hs->has_e = true;
        memcpy(out + pos, hs->e_pub, X25519_KEY_SIZE);
        hs_mix_hash(hs, hs->e_pub, X25519_KEY_SIZE);
        pos += X25519_KEY_SIZE;

        /* ee = DH(e, re) */
        if(!bc_x25519_shared_secret(dh, hs->e_priv, hs->re_pub)) {
            secure_zero(dh, sizeof(dh));
            return false;
        }
        hs_mix_key(hs, dh, sizeof(dh));
        secure_zero(dh, sizeof(dh));

        /* s (encrypted) */
        size_t s_out = 0;
        if(!hs_encrypt_and_hash(hs, hs->s_pub, X25519_KEY_SIZE, out + pos, out_cap - pos, &s_out)) {
            return false;
        }
        pos += s_out;

        /* es = DH(responder.s, initiator.e) */
        if(!bc_x25519_shared_secret(dh, hs->s_priv, hs->re_pub)) {
            secure_zero(dh, sizeof(dh));
            return false;
        }
        hs_mix_key(hs, dh, sizeof(dh));
        secure_zero(dh, sizeof(dh));

        size_t p_out = 0;
        if(!hs_encrypt_and_hash(hs, payload, payload_len, out + pos, out_cap - pos, &p_out)) {
            return false;
        }
        pos += p_out;
        hs->step = 2;
        *out_len = pos;
        return true;
    }

    if(hs->step == 2 && hs->role == BcNoiseRoleInitiator) {
        /* -> s, se */
        if(!hs->has_re) return false;
        size_t s_out = 0;
        if(!hs_encrypt_and_hash(hs, hs->s_pub, X25519_KEY_SIZE, out + pos, out_cap - pos, &s_out)) {
            return false;
        }
        pos += s_out;

        /* se = DH(initiator.s, responder.e) */
        if(!bc_x25519_shared_secret(dh, hs->s_priv, hs->re_pub)) {
            secure_zero(dh, sizeof(dh));
            return false;
        }
        hs_mix_key(hs, dh, sizeof(dh));
        secure_zero(dh, sizeof(dh));

        size_t p_out = 0;
        if(!hs_encrypt_and_hash(hs, payload, payload_len, out + pos, out_cap - pos, &p_out)) {
            return false;
        }
        pos += p_out;
        hs->step = 3;
        *out_len = pos;
        return true;
    }

    return false;
}

bool bc_noise_hs_read_msg(
    BcNoiseHandshake* hs,
    const uint8_t* in,
    size_t in_len,
    uint8_t* payload_out,
    size_t payload_cap,
    size_t* payload_out_len) {
    if(!hs || !in || !payload_out_len) return false;
    size_t pos = 0;
    uint8_t dh[X25519_KEY_SIZE];

    if(hs->step == 0 && hs->role == BcNoiseRoleResponder) {
        /* -> e */
        if(in_len < X25519_KEY_SIZE) return false;
        memcpy(hs->re_pub, in + pos, X25519_KEY_SIZE);
        hs->has_re = true;
        hs_mix_hash(hs, hs->re_pub, X25519_KEY_SIZE);
        pos += X25519_KEY_SIZE;

        if(!hs_decrypt_and_hash(
               hs, in + pos, in_len - pos, payload_out, payload_cap, payload_out_len)) {
            return false;
        }
        hs->step = 1;
        return true;
    }

    if(hs->step == 1 && hs->role == BcNoiseRoleInitiator) {
        /* <- e, ee, s, es */
        if(!hs->has_e || in_len < X25519_KEY_SIZE + (X25519_KEY_SIZE + BC_POLY1305_TAG_SIZE) +
                                      BC_POLY1305_TAG_SIZE) {
            return false;
        }
        memcpy(hs->re_pub, in + pos, X25519_KEY_SIZE);
        hs->has_re = true;
        hs_mix_hash(hs, hs->re_pub, X25519_KEY_SIZE);
        pos += X25519_KEY_SIZE;

        /* ee = DH(e, re) */
        if(!bc_x25519_shared_secret(dh, hs->e_priv, hs->re_pub)) {
            secure_zero(dh, sizeof(dh));
            return false;
        }
        hs_mix_key(hs, dh, sizeof(dh));
        secure_zero(dh, sizeof(dh));

        /* s (48 bytes encrypted) */
        size_t s_enc_len = X25519_KEY_SIZE + BC_POLY1305_TAG_SIZE;
        size_t s_dec_len = 0;
        if(!hs_decrypt_and_hash(
               hs, in + pos, s_enc_len, hs->rs_pub, sizeof(hs->rs_pub), &s_dec_len) ||
           s_dec_len != X25519_KEY_SIZE) {
            return false;
        }
        hs->has_rs = true;
        pos += s_enc_len;

        /* es = DH(initiator.e, responder.s) */
        if(!bc_x25519_shared_secret(dh, hs->e_priv, hs->rs_pub)) {
            secure_zero(dh, sizeof(dh));
            return false;
        }
        hs_mix_key(hs, dh, sizeof(dh));
        secure_zero(dh, sizeof(dh));

        if(!hs_decrypt_and_hash(
               hs, in + pos, in_len - pos, payload_out, payload_cap, payload_out_len)) {
            return false;
        }
        hs->step = 2;
        return true;
    }

    if(hs->step == 2 && hs->role == BcNoiseRoleResponder) {
        /* -> s, se */
        size_t s_enc_len = X25519_KEY_SIZE + BC_POLY1305_TAG_SIZE;
        if(!hs->has_e || in_len < s_enc_len + BC_POLY1305_TAG_SIZE) return false;

        size_t s_dec_len = 0;
        if(!hs_decrypt_and_hash(
               hs, in + pos, s_enc_len, hs->rs_pub, sizeof(hs->rs_pub), &s_dec_len) ||
           s_dec_len != X25519_KEY_SIZE) {
            return false;
        }
        hs->has_rs = true;
        pos += s_enc_len;

        /* se = DH(responder.e, initiator.s) */
        if(!bc_x25519_shared_secret(dh, hs->e_priv, hs->rs_pub)) {
            secure_zero(dh, sizeof(dh));
            return false;
        }
        hs_mix_key(hs, dh, sizeof(dh));
        secure_zero(dh, sizeof(dh));

        if(!hs_decrypt_and_hash(
               hs, in + pos, in_len - pos, payload_out, payload_cap, payload_out_len)) {
            return false;
        }
        hs->step = 3;
        return true;
    }

    return false;
}

bool bc_noise_hs_is_complete(const BcNoiseHandshake* hs) {
    return hs && hs->step == 3;
}

bool bc_noise_hs_split(
    BcNoiseHandshake* hs,
    BcNoiseCipher* send_out,
    BcNoiseCipher* recv_out,
    bool use_extracted_nonce) {
    if(!hs || !send_out || !recv_out || hs->step != 3) return false;
    uint8_t k1[32], k2[32];
    hs_hkdf2(hs->ck, NULL, 0, k1, k2);
    if(hs->role == BcNoiseRoleInitiator) {
        bc_noise_cipher_init(send_out, k1, use_extracted_nonce);
        bc_noise_cipher_init(recv_out, k2, use_extracted_nonce);
    } else {
        bc_noise_cipher_init(send_out, k2, use_extracted_nonce);
        bc_noise_cipher_init(recv_out, k1, use_extracted_nonce);
    }
    secure_zero(k1, sizeof(k1));
    secure_zero(k2, sizeof(k2));
    bc_noise_hs_clear(hs);
    return true;
}
