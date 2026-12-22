/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_CRC_INTERNAL_H_
#define TC_CRC_INTERNAL_H_
#include <tiny_crypto/common.h>

#if TC_GZIP_NEEDS_DECODER || TC_ENABLE_CRC
/* Reflected CRC-32 (polynomial 0xEDB88320) folded into the raw register crc.
 * The caller supplies the initial value and applies any final XOR. data may
 * be NULL when length is 0. */
uint32_t tc_crc32_update(uint32_t crc, const uint8_t* data, size_t length);
#endif

#endif
