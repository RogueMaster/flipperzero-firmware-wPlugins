/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* Streaming BLAKE2 with automatic context cleanup.
 * Contracts: docs/api.md. */
#ifndef TINY_CRYPTO_BLAKE2_HPP_
#define TINY_CRYPTO_BLAKE2_HPP_
#ifndef __cplusplus
#error Do not include blake2.hpp in a C project, include blake2.h instead
#endif

#include <tiny_crypto/blake2.h>
#include <tiny_crypto/common.hpp>

#if TC_ENABLE_BLAKE2
namespace tiny_crypto {
namespace detail {
/** Stream a keyed or unkeyed BLAKE2 digest of the size selected at initialization. */
template <class Context, TC_status (*Init)(Context*, size_t, bytes),
          TC_status (*Update)(Context*, bytes), TC_status (*Final)(Context*, buffer),
          void (*Clear)(Context*)>
class blake2_stream {
  Context ctx_{};

public:
  blake2_stream() noexcept = default;
  blake2_stream(const blake2_stream&) = delete;
  blake2_stream& operator=(const blake2_stream&) = delete;
  ~blake2_stream() noexcept
  {
    clear();
  }

  /** Choose the digest size in bytes and an optional key. An empty key selects unkeyed
   * hashing. */
  TC_CPP_NODISCARD TC_status init(size_t digest_length, bytes key = bytes{nullptr, 0}) noexcept
  {
    return Init(&ctx_, digest_length, key);
  }
  /** Append another message fragment in order. Keep input separate from the active context. */
  TC_CPP_NODISCARD TC_status update(bytes data) noexcept
  {
    return Update(&ctx_, data);
  }
  /** Write the complete digest into an output buffer of the selected length. */
  TC_CPP_NODISCARD TC_status finish(buffer out) noexcept
  {
    return Final(&ctx_, out);
  }
  /** Erase the current state before reuse or early release. */
  void clear() noexcept
  {
    Clear(&ctx_);
  }
};
} // namespace detail

/** init selects the digest length in bytes and an optional key. finish takes
 * a buffer of exactly that length. Successful finish, clear and destruction
 * erase the state. Call init to start another stream. */
using BLAKE2b = detail::blake2_stream<TC_BLAKE2B_ctx, TC_BLAKE2B_init, TC_BLAKE2B_update,
                                      TC_BLAKE2B_final, TC_BLAKE2B_ctx_clear>;
/** Stream BLAKE2s with a digest of 1 to 32 bytes and an optional key of up to 32 bytes. */
using BLAKE2s = detail::blake2_stream<TC_BLAKE2S_ctx, TC_BLAKE2S_init, TC_BLAKE2S_update,
                                      TC_BLAKE2S_final, TC_BLAKE2S_ctx_clear>;
} // namespace tiny_crypto
#endif
#endif
