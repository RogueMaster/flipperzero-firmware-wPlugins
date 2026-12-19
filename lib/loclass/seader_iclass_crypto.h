#pragma once

#include <stdbool.h>
#include <stdint.h>

bool seader_iclass_des_encrypt_block(
    const uint8_t key[8],
    const uint8_t input[8],
    uint8_t output[8]);

bool seader_iclass_des_decrypt_block(
    const uint8_t key[8],
    const uint8_t input[8],
    uint8_t output[8]);
