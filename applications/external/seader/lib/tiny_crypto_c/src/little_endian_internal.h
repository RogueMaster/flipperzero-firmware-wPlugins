/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TINY_CRYPTO_LITTLE_ENDIAN_INTERNAL_H_
#define TINY_CRYPTO_LITTLE_ENDIAN_INTERNAL_H_

#include <stdint.h>

/* Inputs and outputs may be unaligned. */
static inline uint32_t tc_internal_load_le32(const uint8_t* src)
{
  return (uint32_t)src[0] | ((uint32_t)src[1] << 8) | ((uint32_t)src[2] << 16) |
         ((uint32_t)src[3] << 24);
}

static inline void tc_internal_store_le32(uint8_t* dst, uint32_t value)
{
  dst[0] = (uint8_t)value;
  dst[1] = (uint8_t)(value >> 8);
  dst[2] = (uint8_t)(value >> 16);
  dst[3] = (uint8_t)(value >> 24);
}

static inline uint64_t tc_internal_load_le64(const uint8_t* src)
{
  return tc_internal_load_le32(src) | ((uint64_t)tc_internal_load_le32(src + 4) << 32);
}

#endif
