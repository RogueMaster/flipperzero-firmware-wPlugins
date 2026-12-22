/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* HKDF wrappers for hkdf.h.
 * Contracts, statuses and lifetimes follow the C header. Conventions:
 * docs/cpp.md. Library-wide contracts: docs/api.md. */
#ifndef TINY_CRYPTO_HKDF_HPP_
#define TINY_CRYPTO_HKDF_HPP_

#ifndef __cplusplus
#error Do not include hkdf.hpp in a C project, include hkdf.h instead
#endif

#include <tiny_crypto/common.hpp>
#include <tiny_crypto/hkdf.h>

namespace tiny_crypto {

#if TC_ENABLE_HKDF
/* RFC 5869 HKDF. Inputs are borrowed byte spans, and the input keying
 * material is the concatenation of ikm_count spans. extract writes one
 * digest into a digest-sized array. The C functions document the argument
 * and failure rules. */
#define TINY_CRYPTO_HKDF_FAMILY_EXTRACT(N)                                                         \
  TC_CPP_NODISCARD inline TC_status hkdf_sha##N##_extract(                                         \
      bytes salt, const bytes* ikm, size_t ikm_count,                                              \
      uint8_t (&prk)[TC_SHA##N##_DIGESTLEN]) noexcept                                              \
  {                                                                                                \
    return ::TC_HKDF_SHA##N##_extract(salt, ikm, ikm_count, prk);                                  \
  }

#define TINY_CRYPTO_HKDF_FAMILY_EXPAND(N)                                                          \
  TC_CPP_NODISCARD inline TC_status hkdf_sha##N##_expand(bytes prk, bytes info,                    \
                                                         buffer output) noexcept                   \
  {                                                                                                \
    return ::TC_HKDF_SHA##N##_expand(prk, info, output);                                           \
  }

#define TINY_CRYPTO_HKDF_FAMILY_DERIVE(N)                                                          \
  TC_CPP_NODISCARD inline TC_status hkdf_sha##N##_derive(                                          \
      bytes salt, const bytes* ikm, size_t ikm_count, bytes info, buffer output) noexcept          \
  {                                                                                                \
    return ::TC_HKDF_SHA##N##_derive(salt, ikm, ikm_count, info, output);                          \
  }                                                                                                \
  TC_CPP_NODISCARD inline TC_status hkdf_sha##N##_derive(bytes salt, bytes ikm, bytes info,        \
                                                         buffer output) noexcept                   \
  {                                                                                                \
    return hkdf_sha##N##_derive(salt, &ikm, 1, info, output);                                      \
  }

#if TC_HKDF_CAN_EXTRACT(SHA1)
/** Extract one SHA1 digest of pseudorandom key material from the ordered input spans. An
 * empty salt selects the RFC 5869 zero salt. */
TINY_CRYPTO_HKDF_FAMILY_EXTRACT(1)
#endif
#if TC_HKDF_CAN_EXPAND(SHA1)
/** Expand a pseudorandom key of at least one SHA1 digest with info. Request up to 255 digest
 * blocks in the output buffer. */
TINY_CRYPTO_HKDF_FAMILY_EXPAND(1)
#endif
#if TC_HKDF_CAN_DERIVE(SHA1)
/** Run HKDF with SHA1 over the ordered input spans. The output capacity selects the derived
 * length. */
TINY_CRYPTO_HKDF_FAMILY_DERIVE(1)
#endif
#if TC_HKDF_CAN_EXTRACT(SHA224)
/** Extract one SHA224 digest of pseudorandom key material from the ordered input spans. An
 * empty salt selects the RFC 5869 zero salt. */
TINY_CRYPTO_HKDF_FAMILY_EXTRACT(224)
#endif
#if TC_HKDF_CAN_EXPAND(SHA224)
/** Expand a pseudorandom key of at least one SHA224 digest with info. Request up to 255
 * digest blocks in the output buffer. */
TINY_CRYPTO_HKDF_FAMILY_EXPAND(224)
#endif
#if TC_HKDF_CAN_DERIVE(SHA224)
/** Run HKDF with SHA224 over the ordered input spans. The output capacity selects the derived
 * length. */
TINY_CRYPTO_HKDF_FAMILY_DERIVE(224)
#endif
#if TC_HKDF_CAN_EXTRACT(SHA256)
/** Extract one SHA256 digest of pseudorandom key material from the ordered input spans. An
 * empty salt selects the RFC 5869 zero salt. */
TINY_CRYPTO_HKDF_FAMILY_EXTRACT(256)
#endif
#if TC_HKDF_CAN_EXPAND(SHA256)
/** Expand a pseudorandom key of at least one SHA256 digest with info. Request up to 255
 * digest blocks in the output buffer. */
TINY_CRYPTO_HKDF_FAMILY_EXPAND(256)
#endif
#if TC_HKDF_CAN_DERIVE(SHA256)
/** Run HKDF with SHA256 over the ordered input spans. The output capacity selects the derived
 * length. */
TINY_CRYPTO_HKDF_FAMILY_DERIVE(256)
#endif
#if TC_HKDF_CAN_EXTRACT(SHA384)
/** Extract one SHA384 digest of pseudorandom key material from the ordered input spans. An
 * empty salt selects the RFC 5869 zero salt. */
TINY_CRYPTO_HKDF_FAMILY_EXTRACT(384)
#endif
#if TC_HKDF_CAN_EXPAND(SHA384)
/** Expand a pseudorandom key of at least one SHA384 digest with info. Request up to 255
 * digest blocks in the output buffer. */
TINY_CRYPTO_HKDF_FAMILY_EXPAND(384)
#endif
#if TC_HKDF_CAN_DERIVE(SHA384)
/** Run HKDF with SHA384 over the ordered input spans. The output capacity selects the derived
 * length. */
TINY_CRYPTO_HKDF_FAMILY_DERIVE(384)
#endif
#if TC_HKDF_CAN_EXTRACT(SHA512)
/** Extract one SHA512 digest of pseudorandom key material from the ordered input spans. An
 * empty salt selects the RFC 5869 zero salt. */
TINY_CRYPTO_HKDF_FAMILY_EXTRACT(512)
#endif
#if TC_HKDF_CAN_EXPAND(SHA512)
/** Expand a pseudorandom key of at least one SHA512 digest with info. Request up to 255
 * digest blocks in the output buffer. */
TINY_CRYPTO_HKDF_FAMILY_EXPAND(512)
#endif
#if TC_HKDF_CAN_DERIVE(SHA512)
/** Run HKDF with SHA512 over the ordered input spans. The output capacity selects the derived
 * length. */
TINY_CRYPTO_HKDF_FAMILY_DERIVE(512)
#endif

#undef TINY_CRYPTO_HKDF_FAMILY_EXTRACT
#undef TINY_CRYPTO_HKDF_FAMILY_EXPAND
#undef TINY_CRYPTO_HKDF_FAMILY_DERIVE
#endif /* TC_ENABLE_HKDF */

} // namespace tiny_crypto

#endif /* TINY_CRYPTO_HKDF_HPP_ */
