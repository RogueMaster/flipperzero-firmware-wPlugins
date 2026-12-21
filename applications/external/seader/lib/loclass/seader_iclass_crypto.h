#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <tiny_crypto/des.h>

static inline __attribute__((always_inline)) bool seader_iclass_des_block(
    const uint8_t key[8],
    const uint8_t input[8],
    uint8_t output[8],
    bool encrypt) {
    if(!key || !input || !output) return false;

    struct TC_DES_ctx context;
    memcpy(output, input, TC_DES_BLOCKLEN);
    TC_status status =
        TC_DES_init(&context, (TC_bytes){.data = key, .length = TC_DES_KEYLEN});
    if(status == TC_OK) {
        status = encrypt ? TC_DES_ECB_encrypt(
                               &context,
                               (TC_buffer){.data = output, .capacity = TC_DES_BLOCKLEN}) :
                           TC_DES_ECB_decrypt(
                               &context,
                               (TC_buffer){.data = output, .capacity = TC_DES_BLOCKLEN});
    }
    TC_DES_ctx_clear(&context);
    return status == TC_OK;
}

static inline __attribute__((always_inline)) bool seader_iclass_des_encrypt_block(
    const uint8_t key[8],
    const uint8_t input[8],
    uint8_t output[8]) {
    return seader_iclass_des_block(key, input, output, true);
}

static inline __attribute__((always_inline)) bool seader_iclass_des_decrypt_block(
    const uint8_t key[8],
    const uint8_t input[8],
    uint8_t output[8]) {
    return seader_iclass_des_block(key, input, output, false);
}
