/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
/* C++ wrapper for the SP 800-90A DRBGs. The DRBG object owns one TC_DRBG and
 * uninstantiates it on destruction. Results are the C TC_DRBG_result values.
 * Contracts, statuses and lifetimes follow drbg.h. Conventions: docs/cpp.md.
 * Library-wide contracts: docs/api.md. */
#ifndef TINY_CRYPTO_DRBG_HPP_
#define TINY_CRYPTO_DRBG_HPP_

#ifndef __cplusplus
#error Do not include drbg.hpp in a C project, include drbg.h instead
#endif

#include <tiny_crypto/common.hpp>
#include <tiny_crypto/drbg.h>

#if TC_ENABLE_DRBG
namespace tiny_crypto {
typedef ::TC_DRBG_config drbg_config;

/// Copying or moving would duplicate the generator state and repeat output.
class DRBG {
  ::TC_DRBG state_;

public:
  DRBG() noexcept : state_{}
  {}
  ~DRBG() noexcept
  {
    uninstantiate();
  }
  DRBG(const DRBG&) = delete;
  DRBG& operator=(const DRBG&) = delete;
  DRBG(DRBG&&) = delete;
  DRBG& operator=(DRBG&&) = delete;

  /** Instantiate (SP 800-90A section 9.1). entropy supplies entropy_bytes per call, plus the
   * nonce when nonce is empty. A nonce, when given, has at least strength/16 bytes (section
   * 8.6.7). */
  TC_CPP_NODISCARD TC_DRBG_result instantiate(const drbg_config& config, TC_random_source entropy,
                                              bytes nonce, bytes personalization) noexcept
  {
    return ::TC_DRBG_instantiate(&state_, &config, entropy, nonce, personalization);
  }
  /** Reseed with entropy_bytes of fresh entropy and optional additional input (section 9.2).
   * additional is read only during the call and must be disjoint from drbg. */
  TC_CPP_NODISCARD TC_DRBG_result reseed(bytes additional = bytes{nullptr, 0}) noexcept
  {
    return ::TC_DRBG_reseed(&state_, additional);
  }
  // Fill all output.capacity bytes of output.
  /** Fill output.capacity bytes (section 9.3), at most TC_DRBG_MAX_REQUEST_BYTES. output.data
   * may be NULL only when capacity is 0. */
  TC_CPP_NODISCARD TC_DRBG_result generate(buffer output, bool prediction_resistance = false,
                                           bytes additional = bytes{nullptr, 0}) noexcept
  {
    return ::TC_DRBG_generate(&state_, output, prediction_resistance ? 1 : 0, additional);
  }
  /** Wipe the whole context (section 9.4). */
  void uninstantiate() noexcept
  {
    ::TC_DRBG_uninstantiate(&state_);
  }
  /** Split a large output into bounded requests with empty additional input.
   * Use generate for prediction resistance or detailed result codes. */
  TC_CPP_NODISCARD status fill(buffer output) noexcept
  {
    return ::TC_DRBG_random(&state_, output.data, output.capacity);
  }
  // A TC_random_source for the C APIs. This object must outlive it.
  /** A TC_random_source over TC_DRBG_random for RSA key generation, EC, key challenges and
   * PIV secure messaging. The source borrows drbg, which must outlive it. */
  TC_random_source random_source() noexcept
  {
    return ::TC_DRBG_random_source(&state_);
  }
};
} // namespace tiny_crypto
#endif
#endif
