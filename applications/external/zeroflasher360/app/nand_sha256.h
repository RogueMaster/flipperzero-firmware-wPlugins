// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <stddef.h>
#include <stdint.h>
typedef struct {
    uint32_t h[8];
    uint64_t bytes;
    uint8_t block[64];
    size_t used;
} NandSha256;
void nand_sha256_init(NandSha256* s);
void nand_sha256_update(NandSha256* s, const void* data, size_t length);
void nand_sha256_final(NandSha256* s, uint8_t digest[32]);
