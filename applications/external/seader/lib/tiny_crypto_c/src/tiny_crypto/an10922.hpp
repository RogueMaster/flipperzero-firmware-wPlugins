/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* Card key diversification. Storage and result contracts follow an10922.h
 * and docs/api.md. Guide: docs/an10922.md. */
#ifndef TINY_CRYPTO_AN10922_HPP_
#define TINY_CRYPTO_AN10922_HPP_

#ifndef __cplusplus
#error Do not include an10922.hpp in a C project, include an10922.h instead
#endif

#include <tiny_crypto/common.hpp>
#include <tiny_crypto/an10922.h>

#if TC_ENABLE_AN10922
namespace tiny_crypto {

/** Output must be disjoint from both inputs. Success writes one key of the
 * selected width. The caller owns and clears the derived key. */
TC_CPP_NODISCARD inline status an10922_diversify(TC_AN10922_algorithm algorithm, bytes master_key,
                                                 bytes input, buffer key) noexcept
{
  return ::TC_AN10922_diversify(algorithm, master_key, input, key);
}

/** Derive a diversified key from a master key and the card-specific input. Select the
 * matching AES or TDEA profile. */
template <size_t N>
TC_CPP_NODISCARD inline status an10922_diversify(TC_AN10922_algorithm algorithm, bytes master_key,
                                                 bytes input, uint8_t (&key)[N]) noexcept
{
  return an10922_diversify(algorithm, master_key, input, buffer{key, N});
}

} // namespace tiny_crypto
#endif
#endif
