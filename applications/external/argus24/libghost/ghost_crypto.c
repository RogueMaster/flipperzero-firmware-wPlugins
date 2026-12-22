#include "ghost_crypto.h"
#include <string.h>

uint32_t ghost_load32_le(const uint8_t* p) {
    return ((uint32_t)p[0]) | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

void ghost_store32_le(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

uint64_t ghost_load64_le(const uint8_t* p) {
    return ((uint64_t)ghost_load32_le(p)) | ((uint64_t)ghost_load32_le(p + 4) << 32);
}

void ghost_store64_le(uint8_t* p, uint64_t v) {
    ghost_store32_le(p, (uint32_t)(v & 0xFFFFFFFFu));
    ghost_store32_le(p + 4, (uint32_t)((v >> 32) & 0xFFFFFFFFu));
}

bool ghost_ct_equal(const uint8_t* a, const uint8_t* b, size_t len) {
    uint8_t diff = 0;
    for(size_t i = 0; i < len; i++) {
        diff |= (uint8_t)(a[i] ^ b[i]);
    }
    return diff == 0;
}

/* ==================== RFC 8439 ChaCha20 ==================== */

static inline uint32_t rotl32(uint32_t v, int n) {
    return (v << n) | (v >> (32 - n));
}

static inline void chacha_qr(uint32_t* s, int a, int b, int c, int d) {
    s[a] += s[b];
    s[d] ^= s[a];
    s[d] = rotl32(s[d], 16);
    s[c] += s[d];
    s[b] ^= s[c];
    s[b] = rotl32(s[b], 12);
    s[a] += s[b];
    s[d] ^= s[a];
    s[d] = rotl32(s[d], 8);
    s[c] += s[d];
    s[b] ^= s[c];
    s[b] = rotl32(s[b], 7);
}

static void chacha20_block(
    const uint8_t key[32],
    const uint8_t nonce[12],
    uint32_t counter,
    uint8_t out[64]) {
    uint32_t state[16];
    uint32_t working[16];

    state[0] = 0x61707865u; /* "expa" */
    state[1] = 0x3320646eu; /* "nd 3" */
    state[2] = 0x79622d32u; /* "2-by" */
    state[3] = 0x6b206574u; /* "te k" */
    for(int i = 0; i < 8; i++) {
        state[4 + i] = ghost_load32_le(key + (size_t)i * 4u);
    }
    state[12] = counter;
    state[13] = ghost_load32_le(nonce + 0);
    state[14] = ghost_load32_le(nonce + 4);
    state[15] = ghost_load32_le(nonce + 8);

    memcpy(working, state, sizeof(state));
    for(int i = 0; i < 10; i++) {
        /* Column rounds */
        chacha_qr(working, 0, 4, 8, 12);
        chacha_qr(working, 1, 5, 9, 13);
        chacha_qr(working, 2, 6, 10, 14);
        chacha_qr(working, 3, 7, 11, 15);
        /* Diagonal rounds */
        chacha_qr(working, 0, 5, 10, 15);
        chacha_qr(working, 1, 6, 11, 12);
        chacha_qr(working, 2, 7, 8, 13);
        chacha_qr(working, 3, 4, 9, 14);
    }

    for(int i = 0; i < 16; i++) {
        ghost_store32_le(out + (size_t)i * 4u, working[i] + state[i]);
    }
}

void ghost_chacha20_xor(
    const uint8_t key[32],
    const uint8_t nonce[12],
    uint32_t counter,
    const uint8_t* in,
    uint8_t* out,
    size_t len) {
    uint8_t block[64];
    size_t offset = 0;
    while(offset < len) {
        chacha20_block(key, nonce, counter++, block);
        size_t chunk = (len - offset > 64u) ? 64u : (len - offset);
        for(size_t i = 0; i < chunk; i++) {
            out[offset + i] = (uint8_t)(in[offset + i] ^ block[i]);
        }
        offset += chunk;
    }
}

/* ==================== SipHash-2-4 ==================== */

static inline uint64_t rotl64(uint64_t v, int n) {
    return (v << n) | (v >> (64 - n));
}

#define SIPROUND()           \
    do {                     \
        v0 += v1;            \
        v1 = rotl64(v1, 13); \
        v1 ^= v0;            \
        v0 = rotl64(v0, 32); \
        v2 += v3;            \
        v3 = rotl64(v3, 16); \
        v3 ^= v2;            \
        v0 += v3;            \
        v3 = rotl64(v3, 21); \
        v3 ^= v0;            \
        v2 += v1;            \
        v1 = rotl64(v1, 17); \
        v1 ^= v2;            \
        v2 = rotl64(v2, 32); \
    } while(0)

uint64_t ghost_siphash24(const uint8_t key[16], const uint8_t* data, size_t len) {
    uint64_t k0 = ghost_load64_le(key);
    uint64_t k1 = ghost_load64_le(key + 8);
    uint64_t v0 = 0x736f6d6570736575ULL ^ k0;
    uint64_t v1 = 0x646f72616e646f6dULL ^ k1;
    uint64_t v2 = 0x6c7967656e657261ULL ^ k0;
    uint64_t v3 = 0x7465646279746573ULL ^ k1;

    size_t full_blocks = len / 8u;
    for(size_t i = 0; i < full_blocks; i++) {
        uint64_t m = ghost_load64_le(data + i * 8u);
        v3 ^= m;
        SIPROUND();
        SIPROUND();
        v0 ^= m;
    }

    uint64_t b = ((uint64_t)(len & 0xFFu)) << 56;
    const uint8_t* rem = data + full_blocks * 8u;
    switch(len & 7u) {
    case 7:
        b |= ((uint64_t)rem[6]) << 48; /* fallthrough */
    case 6:
        b |= ((uint64_t)rem[5]) << 40; /* fallthrough */
    case 5:
        b |= ((uint64_t)rem[4]) << 32; /* fallthrough */
    case 4:
        b |= ((uint64_t)rem[3]) << 24; /* fallthrough */
    case 3:
        b |= ((uint64_t)rem[2]) << 16; /* fallthrough */
    case 2:
        b |= ((uint64_t)rem[1]) << 8; /* fallthrough */
    case 1:
        b |= ((uint64_t)rem[0]); /* fallthrough */
    default:
        break;
    }

    v3 ^= b;
    SIPROUND();
    SIPROUND();
    v0 ^= b;

    v2 ^= 0xFFu;
    SIPROUND();
    SIPROUND();
    SIPROUND();
    SIPROUND();

    return v0 ^ v1 ^ v2 ^ v3;
}

/* ==================== Room Key & FHSS Derivation ==================== */

static uint8_t sanitize_rf_addr_byte(uint8_t b) {
    /* Nordic nRF24L01+ datasheet recommends avoiding 0x00, 0xFF, 0x55, 0xAA */
    if(b == 0x00u || b == 0xFFu || b == 0x55u || b == 0xAAu) {
        b ^= 0x3Cu;
    }
    return b;
}

void ghost_kdf_room(const char* passphrase, ghost_room_profile_t* out_profile) {
    static const uint8_t init_seed[32] = {'G', 'H', 'O', 'S', 'T', 'P', 'A', 'G', 'E', 'R', '-',
                                          'V', '1', '-', 'R', 'O', 'O', 'M', '-', 'K', 'D', 'F',
                                          '-', 'S', 'E', 'E', 'D', '-', '2', '0', '2', '6'};
    static const uint8_t derive_nonce[12] = {
        'G', 'H', 'O', 'S', 'T', '-', 'D', 'E', 'R', 'I', 'V', 'E'};

    uint8_t seed[32];
    uint8_t block[64];
    memcpy(seed, init_seed, sizeof(seed));

    size_t pass_len = passphrase ? strlen(passphrase) : 0u;
    uint32_t ctr = 1u;

    /* Absorb passphrase in 12-byte chunks (always at least 1 chunk) */
    size_t off = 0u;
    do {
        uint8_t nonce[12];
        memset(nonce, 0, sizeof(nonce));
        size_t take = (pass_len > off) ? (pass_len - off) : 0u;
        if(take > 12u) take = 12u;
        if(take > 0u) memcpy(nonce, passphrase + off, take);
        /* Domain-mix remaining passphrase length into last byte if room */
        nonce[11] ^= (uint8_t)(pass_len & 0xFFu);

        chacha20_block(seed, nonce, ctr++, block);
        for(size_t i = 0; i < 32u; i++) {
            seed[i] ^= block[i];
        }
        off += 12u;
    } while(off < pass_len);

    /* 64 mixing rounds for lightweight key stretching */
    for(uint32_t r = 0; r < 64u; r++) {
        chacha20_block(seed, derive_nonce, 0x1000u + r, block);
        for(size_t i = 0; i < 32u; i++) {
            seed[i] ^= block[i];
        }
    }

    /* Squeeze keys and 5-byte RF pipe address */
    chacha20_block(seed, derive_nonce, 1u, block);
    memcpy(out_profile->enc_key, block, 32u);
    memcpy(out_profile->mac_key, block + 32u, 16u);
    for(size_t i = 0; i < 5u; i++) {
        out_profile->rf_addr[i] = sanitize_rf_addr_byte(block[48u + i]);
    }

    /* Squeeze 16 distinct ISM channels in [GHOST_ISM_MIN_CH .. GHOST_ISM_MAX_CH] */
    const uint8_t ch_span = (uint8_t)(GHOST_ISM_MAX_CH - GHOST_ISM_MIN_CH + 1u); /* 79 */
    bool used[128];
    memset(used, 0, sizeof(used));

    uint8_t picked = 0u;
    uint32_t hop_ctr = 2u;
    uint8_t prev_ch = 0u;

    while(picked < GHOST_HOP_COUNT && hop_ctr < 32u) {
        chacha20_block(seed, derive_nonce, hop_ctr++, block);
        for(size_t i = 0; i < 64u && picked < GHOST_HOP_COUNT; i++) {
            uint8_t cand = (uint8_t)(GHOST_ISM_MIN_CH + (block[i] % ch_span));
            if(used[cand]) continue;
            if(picked > 0u) {
                int diff = (int)cand - (int)prev_ch;
                if(diff < 0) diff = -diff;
                if(diff < 3) continue; /* Enforce >= 3 MHz jump between adjacent hops */
            }
            used[cand] = true;
            out_profile->hop_table[picked++] = cand;
            prev_ch = cand;
        }
    }

    /* Deterministic fallback if needed */
    for(uint8_t ch = GHOST_ISM_MIN_CH; ch <= GHOST_ISM_MAX_CH && picked < GHOST_HOP_COUNT; ch++) {
        if(!used[ch]) {
            used[ch] = true;
            out_profile->hop_table[picked++] = ch;
        }
    }
}
