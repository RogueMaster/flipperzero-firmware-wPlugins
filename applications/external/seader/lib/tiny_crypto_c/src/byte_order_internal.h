/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_BYTE_ORDER_INTERNAL_H
#define TC_BYTE_ORDER_INTERNAL_H
#include <stdint.h>
#include <string.h>
#if defined(_MSC_VER)
#include <stdlib.h>
#endif

/* Callers check the span length. Byte loads also accept unaligned input. */
static inline uint16_t tc_internal_load_be16(const uint8_t* src)
{
  return (uint16_t)((uint16_t)src[0] << 8 | src[1]);
}

static inline uint32_t tc_internal_load_be32(const uint8_t* src)
{
#if (defined(__GNUC__) || defined(__clang__)) && defined(__BYTE_ORDER__) &&                        \
    (__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__)
  uint32_t value;
  memcpy(&value, src, sizeof(value));
  return __builtin_bswap32(value);
#elif (defined(__GNUC__) || defined(__clang__)) && defined(__BYTE_ORDER__) &&                      \
    (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
  uint32_t value;
  memcpy(&value, src, sizeof(value));
  return value;
#elif defined(_MSC_VER)
  uint32_t value;
  memcpy(&value, src, sizeof(value));
  return _byteswap_ulong(value);
#else
  return ((uint32_t)src[0] << 24) | ((uint32_t)src[1] << 16) | ((uint32_t)src[2] << 8) |
         (uint32_t)src[3];
#endif
}

static inline void tc_internal_store_be32(uint8_t* dst, uint32_t value)
{
  dst[0] = (uint8_t)(value >> 24);
  dst[1] = (uint8_t)(value >> 16);
  dst[2] = (uint8_t)(value >> 8);
  dst[3] = (uint8_t)value;
}

static inline uint64_t tc_internal_load_be64(const uint8_t* src)
{
#if defined(__GNUC__) || defined(__clang__)
#if defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__)
  uint64_t value;
  memcpy(&value, src, sizeof(value));
  return __builtin_bswap64(value);
#elif defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
  uint64_t value;
  memcpy(&value, src, sizeof(value));
  return value;
#else
  return ((uint64_t)src[0] << 56) | ((uint64_t)src[1] << 48) | ((uint64_t)src[2] << 40) |
         ((uint64_t)src[3] << 32) | ((uint64_t)src[4] << 24) | ((uint64_t)src[5] << 16) |
         ((uint64_t)src[6] << 8) | (uint64_t)src[7];
#endif
#elif defined(_MSC_VER)
  uint64_t value;
  memcpy(&value, src, sizeof(value));
  return _byteswap_uint64(value);
#else
  uint64_t value = 0;
  unsigned i;
  for (i = 0; i < 8; ++i)
    value = (value << 8) | src[i];
  return value;
#endif
}

static inline void tc_internal_store_be64(uint8_t* dst, uint64_t value)
{
#if defined(__GNUC__) || defined(__clang__)
#if defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__)
  const uint64_t swapped = __builtin_bswap64(value);
  memcpy(dst, &swapped, sizeof(swapped));
#elif defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
  memcpy(dst, &value, sizeof(value));
#else
  unsigned i;
  for (i = 0; i < 8; ++i)
    dst[i] = (uint8_t)(value >> (56u - 8u * i));
#endif
#elif defined(_MSC_VER)
  const uint64_t swapped = _byteswap_uint64(value);
  memcpy(dst, &swapped, sizeof(swapped));
#else
  unsigned i;
  for (i = 0; i < 8; ++i)
    dst[i] = (uint8_t)(value >> (56u - 8u * i));
#endif
}

#endif
