/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* In-place ChaCha20 and Salsa20/20 streams. See stream.h for nonce sizes
 * and counter limits. Contracts: docs/api.md and docs/cpp.md. */
#ifndef TINY_CRYPTO_STREAM_HPP_
#define TINY_CRYPTO_STREAM_HPP_
#ifndef __cplusplus
#error Do not include stream.hpp in a C project, include stream.h instead
#endif

#include <tiny_crypto/stream.h>
#include <tiny_crypto/common.hpp>

#if TC_ENABLE_CHACHA20 || TC_ENABLE_SALSA20
namespace tiny_crypto {
namespace detail {
/** A stream owns the key and the unused bytes of its current block. */
template <typename Context, typename Counter, TC_status (*Init)(Context*, bytes, bytes, Counter),
          TC_status (*Xor)(Context*, buffer), void (*Clear)(Context*)>
class stream_cipher {
  Context ctx_{};

public:
  stream_cipher() noexcept = default;
  stream_cipher(const stream_cipher&) = delete;
  stream_cipher& operator=(const stream_cipher&) = delete;
  ~stream_cipher() noexcept
  {
    clear();
  }

  /** Start a new stream. Use a unique nonce for every message under this key. */
  TC_CPP_NODISCARD TC_status init(bytes key, bytes nonce, Counter counter) noexcept
  {
    return Init(&ctx_, key, nonce, counter);
  }
  /** Encrypt or decrypt in place. A rejected call leaves data and position intact. */
  TC_CPP_NODISCARD TC_status xcrypt(buffer data) noexcept
  {
    return Xor(&ctx_, data);
  }
  /** Erase the current state before reuse or early release. */
  void clear() noexcept
  {
    Clear(&ctx_);
  }
};
} // namespace detail

#if TC_ENABLE_CHACHA20
using ChaCha20 = detail::stream_cipher<TC_ChaCha20_ctx, uint32_t, TC_ChaCha20_init, TC_ChaCha20_xor,
                                       TC_ChaCha20_ctx_clear>;
#endif
#if TC_ENABLE_SALSA20
using Salsa20 = detail::stream_cipher<TC_Salsa20_ctx, uint64_t, TC_Salsa20_init, TC_Salsa20_xor,
                                      TC_Salsa20_ctx_clear>;
#endif
} // namespace tiny_crypto
#endif
#endif
