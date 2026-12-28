#pragma once
#include "../core/fp_types.h"
FpStatus fp_rng(void* out, size_t len);
FpStatus fp_kdf_user(
    const uint8_t* master,
    size_t master_len,
    const uint8_t salt[32],
    uint32_t iterations,
    FpKey32* out);
FpStatus fp_hkdf(
    const uint8_t* ikm,
    size_t ikm_len,
    const uint8_t* salt,
    size_t salt_len,
    const uint8_t* info,
    size_t info_len,
    uint8_t* out,
    size_t out_len);
FpStatus fp_aead_encrypt(
    const FpKey32* key,
    const uint8_t nonce[12],
    const uint8_t* aad,
    size_t aad_len,
    const uint8_t* pt,
    size_t len,
    uint8_t* ct,
    uint8_t tag[16]);
FpStatus fp_aead_decrypt(
    const FpKey32* key,
    const uint8_t nonce[12],
    const uint8_t* aad,
    size_t aad_len,
    const uint8_t* ct,
    size_t len,
    const uint8_t tag[16],
    uint8_t* pt);
FpStatus fp_device_create(const FpId16* vault, FpDeviceBinding* out, FpKey32* device_key);
FpStatus fp_device_unlock(const FpId16* vault, const FpDeviceBinding* in, FpKey32* device_key);
FpStatus fp_derive_normal_kek(
    const FpId16* vault,
    const FpKey32* user,
    const FpKey32* device,
    FpKey32* out);
FpStatus fp_derive_record_key(
    const FpId16* vault,
    const FpKey32* root,
    uint32_t id,
    uint32_t epoch,
    FpKey32* out);
FpStatus fp_derive_index_key(const FpId16* vault, const FpKey32* root, FpKey32* out);
