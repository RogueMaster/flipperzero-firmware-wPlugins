/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include "crc_internal.h"
#include "internal.h"
#include <tiny_crypto/crc.h>

#if TC_GZIP_NEEDS_DECODER || TC_CRC_ENABLE_32
#if TC_RESOURCE_PROFILE != TC_RESOURCE_MICRO
/* 4-bit nibble table (64 B .rodata) for reflected CRC-32 (0xedb88320). */
static const uint32_t crc32_nibble[16] = {
    UINT32_C(0x00000000), UINT32_C(0x1db71064), UINT32_C(0x3b6e20c8), UINT32_C(0x26d930ac),
    UINT32_C(0x76dc4190), UINT32_C(0x6b6b51f4), UINT32_C(0x4db26158), UINT32_C(0x5005713c),
    UINT32_C(0xedb88320), UINT32_C(0xf00f9344), UINT32_C(0xd6d6a3e8), UINT32_C(0xcb61b38c),
    UINT32_C(0x9b64c2b0), UINT32_C(0x86d3d2d4), UINT32_C(0xa00ae278), UINT32_C(0xbdbdf21c)};
#endif

uint32_t tc_crc32_update(uint32_t crc, const uint8_t* data, size_t length)
{
#if TC_RESOURCE_PROFILE != TC_RESOURCE_MICRO
  for (size_t i = 0; i < length; ++i) {
    crc ^= data[i];
    crc = (crc >> 4) ^ crc32_nibble[crc & 0x0fu];
    crc = (crc >> 4) ^ crc32_nibble[crc & 0x0fu];
  }
#else
  const uint32_t polynomial = UINT32_C(0xedb88320);
  for (size_t i = 0; i < length; ++i) {
    crc ^= data[i];
    for (unsigned bit = 0; bit < 8; ++bit)
      crc = (crc >> 1) ^ (polynomial & (UINT32_C(0) - (crc & 1)));
  }
#endif
  return crc;
}
#endif

#if TC_CRC_ENABLE_16
#if TC_RESOURCE_PROFILE != TC_RESOURCE_MICRO
/* 4-bit nibble table (32 B .rodata) for reflected CRC-16 (0x8408). */
static const uint16_t crc16_nibble[16] = {
    UINT16_C(0x0000), UINT16_C(0x1081), UINT16_C(0x2102), UINT16_C(0x3183),
    UINT16_C(0x4204), UINT16_C(0x5285), UINT16_C(0x6306), UINT16_C(0x7387),
    UINT16_C(0x8408), UINT16_C(0x9489), UINT16_C(0xa50a), UINT16_C(0xb58b),
    UINT16_C(0xc60c), UINT16_C(0xd68d), UINT16_C(0xe70e), UINT16_C(0xf78f)};
#endif

static uint16_t crc16_update(uint16_t crc, const uint8_t* data, size_t length)
{
#if TC_RESOURCE_PROFILE != TC_RESOURCE_MICRO
  for (size_t i = 0; i < length; ++i) {
    crc = (uint16_t)(crc ^ data[i]);
    crc = (uint16_t)((crc >> 4) ^ crc16_nibble[crc & 0x0fu]);
    crc = (uint16_t)((crc >> 4) ^ crc16_nibble[crc & 0x0fu]);
  }
#else
  const uint16_t polynomial = UINT16_C(0x8408);
  for (size_t i = 0; i < length; ++i) {
    crc = (uint16_t)(crc ^ data[i]);
    for (unsigned bit = 0; bit < 8; ++bit)
      crc = (uint16_t)((crc >> 1) ^ (polynomial & (UINT16_C(0) - (crc & 1))));
  }
#endif
  return crc;
}
#endif

#if TC_CRC_ENABLE_16 || TC_CRC_ENABLE_32
/* The register is the only output, so it must be disjoint from the input. */
static int crc_args_valid(const void* crc, size_t crc_size, TC_bytes data)
{
  return crc != NULL && tc_internal_span_valid(data.data, data.length) &&
         tc_internal_ranges_disjoint(crc, crc_size, data.data, data.length);
}
#endif

#if TC_CRC_ENABLE_32
TC_status TC_CRC32_update(uint32_t* crc, TC_bytes data)
{
  if (!crc_args_valid(crc, sizeof *crc, data))
    return TC_ERROR;
  *crc = tc_crc32_update(*crc, data.data, data.length);
  return TC_OK;
}
#endif

#if TC_CRC_ENABLE_16
TC_status TC_CRC16_update(uint16_t* crc, TC_bytes data)
{
  if (!crc_args_valid(crc, sizeof *crc, data))
    return TC_ERROR;
  *crc = crc16_update(*crc, data.data, data.length);
  return TC_OK;
}
#endif
