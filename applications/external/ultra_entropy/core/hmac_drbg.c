/* SPDX-License-Identifier: MIT */
#include "hmac_drbg.h"
#include "sha256.h"

#include <string.h>

/* HMAC_DRBG_Update (SP 800-90A 10.1.2.2). provided_data is the
 * concatenation of up to three parts, so callers need no scratch buffer. */
static void drbg_update(
    HmacDrbg* d,
    const uint8_t* p1,
    size_t l1,
    const uint8_t* p2,
    size_t l2,
    const uint8_t* p3,
    size_t l3) {
    const bool has_data = (l1 + l2 + l3) > 0;
    for(uint8_t round = 0; round < (has_data ? 2 : 1); round++) {
        HmacSha256 h;
        hmac_sha256_init(&h, d->key, sizeof(d->key));
        hmac_sha256_update(&h, d->v, sizeof(d->v));
        hmac_sha256_update(&h, &round, 1); /* 0x00, then 0x01 */
        if(l1) hmac_sha256_update(&h, p1, l1);
        if(l2) hmac_sha256_update(&h, p2, l2);
        if(l3) hmac_sha256_update(&h, p3, l3);
        hmac_sha256_final(&h, d->key);
        hmac_sha256(d->key, sizeof(d->key), d->v, sizeof(d->v), d->v);
    }
}

void hmac_drbg_instantiate(
    HmacDrbg* d,
    const uint8_t* entropy,
    size_t entropy_len,
    const uint8_t* nonce,
    size_t nonce_len,
    const uint8_t* personalization,
    size_t personalization_len) {
    memset(d->key, 0x00, sizeof(d->key));
    memset(d->v, 0x01, sizeof(d->v));
    drbg_update(d, entropy, entropy_len, nonce, nonce_len, personalization, personalization_len);
    d->reseed_counter = 1;
    d->instantiated = true;
}

void hmac_drbg_reseed(
    HmacDrbg* d,
    const uint8_t* entropy,
    size_t entropy_len,
    const uint8_t* additional,
    size_t additional_len) {
    drbg_update(d, entropy, entropy_len, additional, additional_len, NULL, 0);
    d->reseed_counter = 1;
}

bool hmac_drbg_generate(
    HmacDrbg* d,
    uint8_t* out,
    size_t out_len,
    const uint8_t* additional,
    size_t additional_len) {
    if(!d->instantiated) return false;
    if(out_len > HMAC_DRBG_MAX_REQUEST_BYTES) return false;
    if(d->reseed_counter > HMAC_DRBG_RESEED_INTERVAL) return false;

    if(additional_len) drbg_update(d, additional, additional_len, NULL, 0, NULL, 0);
    while(out_len) {
        hmac_sha256(d->key, sizeof(d->key), d->v, sizeof(d->v), d->v);
        size_t n = out_len < sizeof(d->v) ? out_len : sizeof(d->v);
        memcpy(out, d->v, n);
        out += n;
        out_len -= n;
    }
    drbg_update(d, additional, additional_len, NULL, 0, NULL, 0);
    d->reseed_counter++;
    return true;
}

void hmac_drbg_wipe(HmacDrbg* d) {
    ue_memzero(d, sizeof(*d));
}
