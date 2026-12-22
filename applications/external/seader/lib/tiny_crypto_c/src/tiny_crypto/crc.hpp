/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* Incremental checksums. Register and result contracts follow crc.h and
 * docs/api.md. See docs/crc.md for wire encodings. */
#ifndef TINY_CRYPTO_CRC_HPP_
#define TINY_CRYPTO_CRC_HPP_

#ifndef __cplusplus
#error Do not include crc.hpp in a C project, include crc.h instead
#endif

#include <tiny_crypto/common.hpp>
#include <tiny_crypto/crc.h>

#if TC_ENABLE_CRC
namespace tiny_crypto {

#if TC_CRC_ENABLE_16
/** Start with TC_CRC16_ISO14443A_INIT or TC_CRC16_ISO14443B_INIT.
 * Complement only the final CRC_B register. */
TC_CPP_NODISCARD inline status crc16_update(uint16_t& crc, bytes data) noexcept
{
  return ::TC_CRC16_update(&crc, data);
}
#endif

#if TC_CRC_ENABLE_32
/** Start with TC_CRC32_INIT. Complement the final register for IEEE CRC-32. */
TC_CPP_NODISCARD inline status crc32_update(uint32_t& crc, bytes data) noexcept
{
  return ::TC_CRC32_update(&crc, data);
}
#endif

} // namespace tiny_crypto
#endif
#endif
