/*
 * SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
/* KBKDF wrappers for kdf.h.
 * Contracts, statuses and lifetimes follow the C header. Conventions:
 * docs/cpp.md. Library-wide contracts: docs/api.md. */
#ifndef TINY_CRYPTO_KDF_HPP_
#define TINY_CRYPTO_KDF_HPP_

#ifndef __cplusplus
#error Do not include kdf.hpp in a C project, include kdf.h instead
#endif

#include <tiny_crypto/common.hpp>
#include <tiny_crypto/kdf.h>

#if TC_ENABLE_KDF || TC_KBKDF_FIXED_INPUT_PUBLIC
namespace tiny_crypto {

#if TC_KBKDF_FIXED_INPUT_PUBLIC
/** Label || 0x00 || Context || [8 * out_len]_32. See TC_KBKDF_fixed_input. */
TC_CPP_NODISCARD inline TC_status kbkdf_fixed_input(bytes label, bytes context, size_t out_len,
                                                    buffer output) noexcept
{
  return TC_KBKDF_fixed_input(label, context, out_len, output);
}

#endif

#if TC_ENABLE_KDF
/** Plain aggregate. Brace-initialize as {counter_bits, counter_location,
 * use_counter}, e.g. kbkdf_params{TC_KBKDF_COUNTER_32, 0, 0} for counter mode. */
typedef ::TC_KBKDF_params kbkdf_params;

/* Status values and contracts follow kdf.h. */
#define TC_CPP_KBKDF_COUNTER(cpp_name, C_NAME)                                                     \
  TC_CPP_NODISCARD inline TC_status cpp_name##_counter(                                            \
      bytes key, const kbkdf_params& params, bytes before, bytes after, buffer out) noexcept       \
  {                                                                                                \
    return TC_KBKDF_##C_NAME##_counter(key, &params, before, after, out);                          \
  }

#define TC_CPP_KBKDF_FEEDBACK(cpp_name, C_NAME)                                                    \
  TC_CPP_NODISCARD inline TC_status cpp_name##_feedback(                                           \
      bytes key, const kbkdf_params& params, bytes iv, bytes fixed, buffer out) noexcept           \
  {                                                                                                \
    return TC_KBKDF_##C_NAME##_feedback(key, &params, iv, fixed, out);                             \
  }

#define TC_CPP_KBKDF_PIPELINE(cpp_name, C_NAME)                                                    \
  TC_CPP_NODISCARD inline TC_status cpp_name##_pipeline(bytes key, const kbkdf_params& params,     \
                                                        bytes fixed, buffer out) noexcept          \
  {                                                                                                \
    return TC_KBKDF_##C_NAME##_pipeline(key, &params, fixed, out);                                 \
  }

#if TC_KBKDF_HMAC_MODE(SHA1, COUNTER)
/** @brief KBKDF counter mode with HMAC-SHA-1 (h = 20). */
TC_CPP_KBKDF_COUNTER(kbkdf_hmac_sha1, HMAC_SHA1)
#endif
#if TC_KBKDF_HMAC_MODE(SHA1, FEEDBACK)
/** @brief KBKDF feedback mode with HMAC-SHA-1 (h = 20). */
TC_CPP_KBKDF_FEEDBACK(kbkdf_hmac_sha1, HMAC_SHA1)
#endif
#if TC_KBKDF_HMAC_MODE(SHA1, PIPELINE)
/** @brief KBKDF double-pipeline mode with HMAC-SHA-1 (h = 20). */
TC_CPP_KBKDF_PIPELINE(kbkdf_hmac_sha1, HMAC_SHA1)
#endif
#if TC_KBKDF_HMAC_MODE(SHA224, COUNTER)
/** @brief KBKDF counter mode with HMAC-SHA-224 (h = 28). */
TC_CPP_KBKDF_COUNTER(kbkdf_hmac_sha224, HMAC_SHA224)
#endif
#if TC_KBKDF_HMAC_MODE(SHA224, FEEDBACK)
/** @brief KBKDF feedback mode with HMAC-SHA-224 (h = 28). */
TC_CPP_KBKDF_FEEDBACK(kbkdf_hmac_sha224, HMAC_SHA224)
#endif
#if TC_KBKDF_HMAC_MODE(SHA224, PIPELINE)
/** @brief KBKDF double-pipeline mode with HMAC-SHA-224 (h = 28). */
TC_CPP_KBKDF_PIPELINE(kbkdf_hmac_sha224, HMAC_SHA224)
#endif
#if TC_KBKDF_HMAC_MODE(SHA256, COUNTER)
/** @brief KBKDF counter mode with HMAC-SHA-256 (h = 32). */
TC_CPP_KBKDF_COUNTER(kbkdf_hmac_sha256, HMAC_SHA256)
#endif
#if TC_KBKDF_HMAC_MODE(SHA256, FEEDBACK)
/** @brief KBKDF feedback mode with HMAC-SHA-256 (h = 32). */
TC_CPP_KBKDF_FEEDBACK(kbkdf_hmac_sha256, HMAC_SHA256)
#endif
#if TC_KBKDF_HMAC_MODE(SHA256, PIPELINE)
/** @brief KBKDF double-pipeline mode with HMAC-SHA-256 (h = 32). */
TC_CPP_KBKDF_PIPELINE(kbkdf_hmac_sha256, HMAC_SHA256)
#endif
#if TC_KBKDF_HMAC_MODE(SHA384, COUNTER)
/** @brief KBKDF counter mode with HMAC-SHA-384 (h = 48). */
TC_CPP_KBKDF_COUNTER(kbkdf_hmac_sha384, HMAC_SHA384)
#endif
#if TC_KBKDF_HMAC_MODE(SHA384, FEEDBACK)
/** @brief KBKDF feedback mode with HMAC-SHA-384 (h = 48). */
TC_CPP_KBKDF_FEEDBACK(kbkdf_hmac_sha384, HMAC_SHA384)
#endif
#if TC_KBKDF_HMAC_MODE(SHA384, PIPELINE)
/** @brief KBKDF double-pipeline mode with HMAC-SHA-384 (h = 48). */
TC_CPP_KBKDF_PIPELINE(kbkdf_hmac_sha384, HMAC_SHA384)
#endif
#if TC_KBKDF_HMAC_MODE(SHA512, COUNTER)
/** @brief KBKDF counter mode with HMAC-SHA-512 (h = 64). */
TC_CPP_KBKDF_COUNTER(kbkdf_hmac_sha512, HMAC_SHA512)
#endif
#if TC_KBKDF_HMAC_MODE(SHA512, FEEDBACK)
/** @brief KBKDF feedback mode with HMAC-SHA-512 (h = 64). */
TC_CPP_KBKDF_FEEDBACK(kbkdf_hmac_sha512, HMAC_SHA512)
#endif
#if TC_KBKDF_HMAC_MODE(SHA512, PIPELINE)
/** @brief KBKDF double-pipeline mode with HMAC-SHA-512 (h = 64). */
TC_CPP_KBKDF_PIPELINE(kbkdf_hmac_sha512, HMAC_SHA512)
#endif

#if TC_AES_CMAC_KDF_MODE_MASK(COUNTER)
/** @brief KBKDF counter mode with AES-CMAC (h = 16). */
TC_CPP_KBKDF_COUNTER(kbkdf_aes_cmac, AES_CMAC)
#endif
#if TC_AES_CMAC_KDF_MODE_MASK(FEEDBACK)
/** @brief KBKDF feedback mode with AES-CMAC (h = 16). */
TC_CPP_KBKDF_FEEDBACK(kbkdf_aes_cmac, AES_CMAC)
#endif
#if TC_AES_CMAC_KDF_MODE_MASK(PIPELINE)
/** @brief KBKDF double-pipeline mode with AES-CMAC (h = 16). */
TC_CPP_KBKDF_PIPELINE(kbkdf_aes_cmac, AES_CMAC)
#endif
#if TC_DES_CMAC_KDF_MODE_MASK(COUNTER)
/** @brief KBKDF counter mode with DES/TDEA-CMAC (h = 8). */
TC_CPP_KBKDF_COUNTER(kbkdf_des_cmac, DES_CMAC)
#endif
#if TC_DES_CMAC_KDF_MODE_MASK(FEEDBACK)
/** @brief KBKDF feedback mode with DES/TDEA-CMAC (h = 8). */
TC_CPP_KBKDF_FEEDBACK(kbkdf_des_cmac, DES_CMAC)
#endif
#if TC_DES_CMAC_KDF_MODE_MASK(PIPELINE)
/** @brief KBKDF double-pipeline mode with DES/TDEA-CMAC (h = 8). */
TC_CPP_KBKDF_PIPELINE(kbkdf_des_cmac, DES_CMAC)
#endif

#undef TC_CPP_KBKDF_COUNTER
#undef TC_CPP_KBKDF_FEEDBACK
#undef TC_CPP_KBKDF_PIPELINE

#endif /* TC_ENABLE_KDF */

} // namespace tiny_crypto
#endif

#endif /* TINY_CRYPTO_KDF_HPP_ */
