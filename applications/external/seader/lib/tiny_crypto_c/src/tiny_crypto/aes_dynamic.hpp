/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* AESDynamic and AESDynamicCMAC classes for aes_dynamic.h.
 * Contracts, statuses and lifetimes follow the C header. Conventions:
 * docs/cpp.md. Library-wide contracts: docs/api.md. */
#ifndef TINY_CRYPTO_AES_DYNAMIC_HPP_
#define TINY_CRYPTO_AES_DYNAMIC_HPP_

#ifndef __cplusplus
#error Do not include aes_dynamic.hpp in a C project, include aes_dynamic.h instead
#endif

#include <tiny_crypto/common.hpp>
#include <tiny_crypto/aes_dynamic.h>
#if TC_AES_DYNAMIC_KEY_MASK || TC_AES_DYNAMIC_CMAC_MASK

namespace tiny_crypto {

#if TC_AES_DYNAMIC_KEY_MASK
/** AES with a key length chosen at init: 16, 24 or 32 bytes. The key is a
 * borrowed span disjoint from the object. A failed init leaves the object
 * unkeyed. The destructor clears the key schedule. */
class AESDynamic {
  TC_AES_dynamic_key ctx_;

public:
  AESDynamic() noexcept : ctx_{}
  {}
  ~AESDynamic() noexcept
  {
    clear();
  }
  AESDynamic(const AESDynamic&) = delete;
  AESDynamic& operator=(const AESDynamic&) = delete;
  /** Load the key. Check for TC_OK before using the cipher. */
  TC_CPP_NODISCARD TC_status init(bytes key) noexcept
  {
    return ::TC_AES_dynamic_key_init(&ctx_, TC_bytes{key.data, key.length});
  }
  /** Load the key. Check for TC_OK before using the cipher. */
  template <size_t N> TC_CPP_NODISCARD TC_status init(const uint8_t (&key)[N]) noexcept
  {
    return init(bytes{key, N});
  }
  /** Wipe the key schedule. */
  void clear() noexcept
  {
    ::TC_AES_dynamic_key_clear(&ctx_);
  }
#if TC_AES_DYNAMIC_BLOCK_ENCRYPT_MASK
  /** Encrypt one 16-byte block in place. Use a message mode for longer inputs. */
  TC_CPP_NODISCARD TC_status encrypt(uint8_t (&block)[16]) const noexcept
  {
    return ::TC_AES_dynamic_encrypt(&ctx_, TC_buffer{block, TC_AES_BLOCKLEN});
  }
#endif
#if TC_AES_DYNAMIC_BLOCK_DECRYPT_MASK
  /** Decrypt one 16-byte block in place. Use a message mode for longer inputs. */
  TC_CPP_NODISCARD TC_status decrypt(uint8_t (&block)[16]) const noexcept
  {
    return ::TC_AES_dynamic_decrypt(&ctx_, TC_buffer{block, TC_AES_BLOCKLEN});
  }
#endif
#if TC_AES_DYNAMIC_CBC_ENCRYPT_MASK
  /** Encrypt whole 16-byte blocks in place. The IV advances between calls. Handle padding
   * separately. */
  TC_CPP_NODISCARD TC_status cbc_encrypt(uint8_t (&iv)[16], buffer data) const noexcept
  {
    return ::TC_AES_dynamic_CBC_encrypt(&ctx_, TC_buffer{iv, TC_AES_BLOCKLEN}, data);
  }
  /** Encrypt whole 16-byte blocks in place. The IV advances between calls. Handle padding
   * separately. */
  template <size_t N>
  TC_CPP_NODISCARD TC_status cbc_encrypt(uint8_t (&iv)[16], uint8_t (&data)[N]) const noexcept
  {
    return cbc_encrypt(iv, buffer{data, N});
  }
#endif
#if TC_AES_DYNAMIC_CBC_DECRYPT_MASK
  /** Decrypt whole 16-byte blocks in place. The IV advances between calls. Handle padding
   * separately. */
  TC_CPP_NODISCARD TC_status cbc_decrypt(uint8_t (&iv)[16], buffer data) const noexcept
  {
    return ::TC_AES_dynamic_CBC_decrypt(&ctx_, TC_buffer{iv, TC_AES_BLOCKLEN}, data);
  }
  /** Decrypt whole 16-byte blocks in place. The IV advances between calls. Handle padding
   * separately. */
  template <size_t N>
  TC_CPP_NODISCARD TC_status cbc_decrypt(uint8_t (&iv)[16], uint8_t (&data)[N]) const noexcept
  {
    return cbc_decrypt(iv, buffer{data, N});
  }
#endif
#if TC_AES_DYNAMIC_CMAC_VERIFY_MASK
  /** Verify a full 16-byte tag using an expanded key. Keep the message and tag separate from the key. */
  TC_CPP_NODISCARD TC_status verify_cmac(bytes message, bytes tag) const noexcept
  {
    return ::TC_AES_dynamic_CMAC_verify(&ctx_, message, tag);
  }
#endif
};

#endif

#if TC_AES_DYNAMIC_CMAC_MASK
/** Streaming AES-CMAC with a key length chosen at init. finish writes the full
 * 16-byte tag and consumes the key. A failed init, finish and clear leave the
 * object unkeyed. The destructor clears the context. */
class AESDynamicCMAC {
  TC_AES_dynamic_CMAC ctx_;

public:
  AESDynamicCMAC() noexcept : ctx_{}
  {}
  ~AESDynamicCMAC() noexcept
  {
    clear();
  }
  AESDynamicCMAC(const AESDynamicCMAC&) = delete;
  AESDynamicCMAC& operator=(const AESDynamicCMAC&) = delete;
  /** Initialize the MAC with the supplied key before processing message fragments. */
  TC_CPP_NODISCARD TC_status init(bytes key) noexcept
  {
    return ::TC_AES_dynamic_CMAC_init(&ctx_, TC_bytes{key.data, key.length});
  }
  /** Initialize the MAC with the supplied key before processing message fragments. */
  template <size_t N> TC_CPP_NODISCARD TC_status init(const uint8_t (&key)[N]) noexcept
  {
    return init(bytes{key, N});
  }
  /** Append another message fragment in order. Keep input separate from the active context. */
  TC_CPP_NODISCARD TC_status update(bytes data) noexcept
  {
    return ::TC_AES_dynamic_CMAC_update(&ctx_, TC_bytes{data.data, data.length});
  }
  /** Append another message fragment in order. Keep input separate from the active context. */
  template <size_t N> TC_CPP_NODISCARD TC_status update(const uint8_t (&data)[N]) noexcept
  {
    return update(bytes{data, N});
  }
  /** Finish the message and write the CMAC tag to a separate output buffer. */
  TC_CPP_NODISCARD TC_status finish(uint8_t (&tag)[16]) noexcept
  {
    return ::TC_AES_dynamic_CMAC_final(&ctx_, TC_buffer{tag, TC_AES_BLOCKLEN});
  }
  /** Wipe the AES dynamic CMAC state before releasing or reusing its storage. */
  void clear() noexcept
  {
    ::TC_AES_dynamic_CMAC_clear(&ctx_);
  }
};
#endif
} // namespace tiny_crypto
#endif
#endif
