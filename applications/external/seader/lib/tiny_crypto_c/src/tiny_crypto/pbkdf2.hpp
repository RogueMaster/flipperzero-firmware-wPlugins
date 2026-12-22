/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* PBKDF2 wrappers. Byte spans and failure behavior follow pbkdf2.h.
 * Contracts: docs/api.md. */
#ifndef TINY_CRYPTO_PBKDF2_HPP_
#define TINY_CRYPTO_PBKDF2_HPP_

#ifndef __cplusplus
#error Do not include pbkdf2.hpp in a C project, include pbkdf2.h instead
#endif

#include <tiny_crypto/common.hpp>
#include <tiny_crypto/pbkdf2.h>

#if TC_ENABLE_PBKDF2
namespace tiny_crypto {

#define TINY_CRYPTO_PBKDF2_DECLARE(N)                                                              \
  TC_CPP_NODISCARD inline TC_status pbkdf2_hmac_sha##N##_derive_bounded(                           \
      bytes password, bytes salt, uint32_t iterations, uint32_t max_hmac_calls,                    \
      buffer output) noexcept                                                                      \
  {                                                                                                \
    return ::TC_PBKDF2_HMAC_SHA##N##_derive_bounded(password, salt, iterations, max_hmac_calls,    \
                                                    output);                                       \
  }

#if TC_ENABLE_SHA1
/** Derive output.capacity bytes using PBKDF2 with HMAC-SHA1. Each digest block costs
 * iterations calls. */
TINY_CRYPTO_PBKDF2_DECLARE(1)
#endif
#if TC_ENABLE_SHA224
/** Derive output.capacity bytes using PBKDF2 with HMAC-SHA224. Each digest block costs
 * iterations calls. */
TINY_CRYPTO_PBKDF2_DECLARE(224)
#endif
#if TC_ENABLE_SHA256
/** Derive output.capacity bytes using PBKDF2 with HMAC-SHA256. Each digest block costs
 * iterations calls. */
TINY_CRYPTO_PBKDF2_DECLARE(256)
#endif
#if TC_ENABLE_SHA384
/** Derive output.capacity bytes using PBKDF2 with HMAC-SHA384. Each digest block costs
 * iterations calls. */
TINY_CRYPTO_PBKDF2_DECLARE(384)
#endif
#if TC_ENABLE_SHA512
/** Derive output.capacity bytes using PBKDF2 with HMAC-SHA512. Each digest block costs
 * iterations calls. */
TINY_CRYPTO_PBKDF2_DECLARE(512)
#endif

#undef TINY_CRYPTO_PBKDF2_DECLARE
} // namespace tiny_crypto
#endif /* TC_ENABLE_PBKDF2 */
#endif /* TINY_CRYPTO_PBKDF2_HPP_ */
