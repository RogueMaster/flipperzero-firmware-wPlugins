/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* Key wrap functions for aes_kw.h.
 * Contracts, statuses and lifetimes follow the C header. Conventions:
 * docs/cpp.md. Library-wide contracts: docs/api.md. */
#ifndef TINY_CRYPTO_AES_KW_HPP_
#define TINY_CRYPTO_AES_KW_HPP_

#ifndef __cplusplus
#error Do not include aes_kw.hpp in a C project, include aes_kw.h instead
#endif

#include <tiny_crypto/common.hpp>
#include <tiny_crypto/aes_kw.h>
#if TC_ENABLE_AES && TC_AES_ENABLE_KW

namespace tiny_crypto {

/* SP 800-38F KW and KWP under a borrowed KEK span. The KEK length follows
 * selected widths for the operation. key_data_length receives the KWP key data
 * length on TC_OK only. */
#if TC_AES_KW_WRAP_MASK
/** KW-AE (SP 800-38F section 6.2 Algorithm 3, RFC 3394 section 2.2.1). key_data is 16 to
 * TC_AES_KW_MAX_KEY_DATA_BYTES bytes, a multiple of 8. wrapped needs
 * TC_AES_KW_WRAPPED_BYTES(key_data.length) bytes of capacity, and exactly that many are
 * written. */
TC_CPP_NODISCARD inline TC_status aes_kw_wrap(bytes kek, bytes key_data, buffer wrapped) noexcept
{
  return ::TC_AES_KW_wrap(kek, key_data, wrapped);
}
#endif
#if TC_AES_KW_UNWRAP_MASK
/** KW-AD (SP 800-38F section 6.2 Algorithm 4, RFC 3394 section 2.2.2). wrapped is 24 to
 * TC_AES_KW_MAX_WRAPPED_BYTES bytes, a multiple of 8. key_data needs
 * TC_AES_KW_UNWRAPPED_BYTES(wrapped.length) bytes of capacity. */
TC_CPP_NODISCARD inline TC_status aes_kw_unwrap(bytes kek, bytes wrapped, buffer key_data) noexcept
{
  return ::TC_AES_KW_unwrap(kek, wrapped, key_data);
}
#endif
#if TC_AES_KWP_WRAP_MASK
/** KWP-AE (SP 800-38F section 6.3 Algorithm 5, RFC 5649 section 4.1). key_data is 1 to
 * TC_AES_KWP_MAX_KEY_DATA_BYTES bytes. wrapped needs
 * TC_AES_KWP_WRAPPED_BYTES(key_data.length) bytes of capacity, and exactly that many are
 * written. */
TC_CPP_NODISCARD inline TC_status aes_kwp_wrap(bytes kek, bytes key_data, buffer wrapped) noexcept
{
  return ::TC_AES_KWP_wrap(kek, key_data, wrapped);
}
#endif
#if TC_AES_KWP_UNWRAP_MASK
/** KWP-AD (SP 800-38F section 6.3 Algorithm 6, RFC 5649 section 4.2). wrapped is 16 to
 * TC_AES_KWP_MAX_WRAPPED_BYTES bytes, a multiple of 8. key_data needs
 * TC_AES_KW_UNWRAPPED_BYTES(wrapped.length) bytes of capacity and serves as the working
 * area. */
TC_CPP_NODISCARD inline TC_status aes_kwp_unwrap(bytes kek, bytes wrapped, buffer key_data,
                                                 size_t& key_data_length) noexcept
{
  return ::TC_AES_KWP_unwrap(kek, wrapped, key_data, &key_data_length);
}
#endif

} // namespace tiny_crypto

#endif
#endif
