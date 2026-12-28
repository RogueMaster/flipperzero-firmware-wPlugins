#include "fp_crypto.h"
#include "../core/fp_memory.h"
#include <furi_hal.h>
#include <furi_hal_crypto.h>
#include <mbedtls/md.h>
#include <mbedtls/sha256.h>
#include <string.h>

FpStatus fp_rng(void* out, size_t len) {
    if(!out || !len) return FpStatusInvalid;
    furi_hal_random_fill_buf(out, len);
    return FpStatusOk;
}

FpStatus fp_kdf_user(const uint8_t* master, size_t master_len, const uint8_t salt[32],
                     uint32_t iterations, FpKey32* out) {
    if(!master || !master_len || master_len > FP_MASTER_MAX || !salt || !out)
        return FpStatusInvalid;
    if(iterations < FP_PBKDF2_MIN || iterations > FP_PBKDF2_MAX) return FpStatusDenied;
    _Static_assert(FP_MASTER_MAX <= 64, "PBKDF2 pad assumes a SHA-256 block-sized key");
    mbedtls_sha256_context inner, outer, work;
    mbedtls_sha256_init(&inner);
    mbedtls_sha256_init(&outer);
    mbedtls_sha256_init(&work);
    uint8_t pad[64], block[36], u[32];
    memset(pad, 0x36, sizeof(pad));
    for(size_t i = 0; i < master_len; ++i)
        pad[i] ^= master[i];
    int result = mbedtls_sha256_starts(&inner, 0);
    if(!result) result = mbedtls_sha256_update(&inner, pad, sizeof(pad));
    for(size_t i = 0; i < sizeof(pad); ++i)
        pad[i] ^= 0x36 ^ 0x5c;
    if(!result) result = mbedtls_sha256_starts(&outer, 0);
    if(!result) result = mbedtls_sha256_update(&outer, pad, sizeof(pad));
    fp_secure_zero(pad, sizeof(pad));

    memcpy(block, salt, 32);
    memcpy(block + 32, "\0\0\0\1", 4);
    memset(out->b, 0, sizeof(out->b));
    for(uint32_t i = 0; !result && i < iterations; ++i) {
        // HMAC's two fixed 64-byte prefixes are identical in all rounds.
        mbedtls_sha256_clone(&work, &inner);
        result = mbedtls_sha256_update(&work, i ? u : block, i ? sizeof(u) : sizeof(block));
        if(!result) result = mbedtls_sha256_finish(&work, u);
        if(!result) {
            mbedtls_sha256_clone(&work, &outer);
            result = mbedtls_sha256_update(&work, u, sizeof(u));
        }
        if(!result) result = mbedtls_sha256_finish(&work, u);
        if(!result)
            for(size_t j = 0; j < sizeof(u); ++j)
                out->b[j] ^= u[j];
    }

    mbedtls_sha256_free(&work);
    mbedtls_sha256_free(&inner);
    mbedtls_sha256_free(&outer);
    fp_secure_zero(u, sizeof(u));
    if(result) fp_secure_zero(out, sizeof(*out));
    return result ? FpStatusCrypto : FpStatusOk;
}

/* FVLT2 only derives one SHA-256 block (RFC 5869). */
FpStatus fp_hkdf(const uint8_t* ikm, size_t ikm_len, const uint8_t* salt, size_t salt_len,
                 const uint8_t* info, size_t info_len, uint8_t* out, size_t out_len) {
    if(!ikm || !out || out_len != 32 || (!info && info_len)) return FpStatusInvalid;
    const uint8_t zero_salt[32] = {0};
    if(!salt) {
        salt = zero_salt;
        salt_len = sizeof(zero_salt);
    }
    const mbedtls_md_info_t* md = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    if(!md) return FpStatusCrypto;
    uint8_t prk[32];
    int r = mbedtls_md_hmac(md, salt, salt_len, ikm, ikm_len, prk);
    mbedtls_md_context_t ctx;
    mbedtls_md_init(&ctx);
    if(!r) r = mbedtls_md_setup(&ctx, md, 1);
    if(!r) r = mbedtls_md_hmac_starts(&ctx, prk, sizeof(prk));
    if(!r && info_len) r = mbedtls_md_hmac_update(&ctx, info, info_len);
    const uint8_t counter = 1;
    if(!r) r = mbedtls_md_hmac_update(&ctx, &counter, 1);
    if(!r) r = mbedtls_md_hmac_finish(&ctx, out);
    mbedtls_md_free(&ctx);
    fp_secure_zero(prk, sizeof(prk));
    if(r) fp_secure_zero(out, out_len);
    return r ? FpStatusCrypto : FpStatusOk;
}

FpStatus fp_aead_encrypt(const FpKey32* key, const uint8_t nonce[12], const uint8_t* aad,
                         size_t aad_len, const uint8_t* pt, size_t len, uint8_t* ct,
                         uint8_t tag[16]) {
    if(!key || !nonce || (!pt && len) || (!ct && len) || !tag) return FpStatusInvalid;
    FuriHalCryptoGCMState s =
        furi_hal_crypto_gcm_encrypt_and_tag(key->b, nonce, aad, aad_len, pt, ct, len, tag);
    if(s != FuriHalCryptoGCMStateOk) {
        if(ct) fp_secure_zero(ct, len);
        fp_secure_zero(tag, 16);
        return FpStatusCrypto;
    }
    return FpStatusOk;
}
FpStatus fp_aead_decrypt(const FpKey32* key, const uint8_t nonce[12], const uint8_t* aad,
                         size_t aad_len, const uint8_t* ct, size_t len, const uint8_t tag[16],
                         uint8_t* pt) {
    if(!key || !nonce || (!ct && len) || (!pt && len) || !tag) return FpStatusInvalid;
    FuriHalCryptoGCMState s =
        furi_hal_crypto_gcm_decrypt_and_verify(key->b, nonce, aad, aad_len, ct, pt, len, tag);
    if(s != FuriHalCryptoGCMStateOk) {
        if(pt) fp_secure_zero(pt, len);
        return s == FuriHalCryptoGCMStateAuthFailure ? FpStatusAuthFailed : FpStatusCrypto;
    }
    return FpStatusOk;
}

static FpStatus seed_to_key(const FpId16* vault, const uint8_t seed[32], FpKey32* out) {
    static const uint8_t info[] = "FlipperPass/FVLT2/DEVICE-FACTOR";
    return fp_hkdf(seed, 32, vault->b, 16, info, sizeof(info) - 1, out->b, 32);
}
FpStatus fp_device_create(const FpId16* vault, FpDeviceBinding* out, FpKey32* device_key) {
    _Alignas(4) uint8_t seed[32] = {0};
    if(!vault || !out || !device_key) return FpStatusInvalid;
    memset(out, 0, sizeof(*out));
    if(fp_rng(seed, 32) || fp_rng(out->iv, 16)) {
        fp_secure_zero(seed, 32);
        return FpStatusCrypto;
    }
    out->algorithm = 1;
    out->version = 1;
    out->slot = FP_DEVICE_SLOT;
    if(!furi_hal_crypto_enclave_ensure_key(FP_DEVICE_SLOT) ||
       !furi_hal_crypto_enclave_load_key(FP_DEVICE_SLOT, out->iv)) {
        fp_secure_zero(seed, 32);
        return FpStatusUnavailable;
    }
    bool ok = furi_hal_crypto_encrypt(seed, out->ciphertext, 32);
    furi_hal_crypto_enclave_unload_key(FP_DEVICE_SLOT);
    if(!ok) {
        fp_secure_zero(seed, 32);
        return FpStatusCrypto;
    }
    FpStatus r = seed_to_key(vault, seed, device_key);
    fp_secure_zero(seed, 32);
    return r;
}
FpStatus fp_device_unlock(const FpId16* vault, const FpDeviceBinding* in, FpKey32* device_key) {
    _Alignas(4) uint8_t seed[32] = {0};
    if(!vault || !in || !device_key) return FpStatusInvalid;
    if(in->algorithm != 1 || in->version != 1 || in->slot != FP_DEVICE_SLOT) return FpStatusCorrupt;
    if(!furi_hal_crypto_enclave_load_key(FP_DEVICE_SLOT, in->iv)) return FpStatusUnavailable;
    bool ok = furi_hal_crypto_decrypt(in->ciphertext, seed, 32);
    furi_hal_crypto_enclave_unload_key(FP_DEVICE_SLOT);
    if(!ok) {
        fp_secure_zero(seed, 32);
        return FpStatusCrypto;
    }
    FpStatus r = seed_to_key(vault, seed, device_key);
    fp_secure_zero(seed, 32);
    return r;
}

static FpStatus derive2(const char* label, const FpId16* vault, const uint8_t* ikm, size_t n,
                        FpKey32* out) {
    return fp_hkdf(ikm, n, vault->b, 16, (const uint8_t*)label, strlen(label), out->b, 32);
}
FpStatus fp_derive_normal_kek(const FpId16* vault, const FpKey32* user, const FpKey32* device,
                              FpKey32* out) {
    uint8_t ikm[64];
    memcpy(ikm, user->b, 32);
    memcpy(ikm + 32, device->b, 32);
    FpStatus r = derive2("FlipperPass/FVLT2/KEK/NORMAL", vault, ikm, 64, out);
    fp_secure_zero(ikm, 64);
    return r;
}
FpStatus fp_derive_index_key(const FpId16* vault, const FpKey32* root, FpKey32* out) {
    return derive2("FlipperPass/FVLT2/INDEX-DIRECTORY", vault, root->b, 32, out);
}
FpStatus fp_derive_record_key(const FpId16* vault, const FpKey32* root, uint32_t id, uint32_t epoch,
                              FpKey32* out) {
    uint8_t info[64];
    const char* p = "FlipperPass/FVLT2/RECORD";
    size_t n = strlen(p);
    memcpy(info, p, n);
    info[n++] = (uint8_t)id;
    info[n++] = (uint8_t)(id >> 8);
    info[n++] = (uint8_t)(id >> 16);
    info[n++] = (uint8_t)(id >> 24);
    info[n++] = (uint8_t)epoch;
    info[n++] = (uint8_t)(epoch >> 8);
    info[n++] = (uint8_t)(epoch >> 16);
    info[n++] = (uint8_t)(epoch >> 24);
    return fp_hkdf(root->b, 32, vault->b, 16, info, n, out->b, 32);
}
