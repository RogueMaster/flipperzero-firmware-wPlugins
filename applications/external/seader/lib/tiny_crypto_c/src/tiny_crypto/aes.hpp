/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* AES, GCM and AES-CMAC classes and the one-shot AEAD and MAC functions for aes.h.
 * Contracts, statuses and lifetimes follow the C header. Conventions:
 * docs/cpp.md. Library-wide contracts: docs/api.md. */
#ifndef TINY_CRYPTO_AES_HPP_
#define TINY_CRYPTO_AES_HPP_

#ifndef __cplusplus
#error Do not include aes.hpp in a C project, include aes.h instead
#endif

#include <tiny_crypto/aes.h>
#include <tiny_crypto/common.hpp>
#if TC_ENABLE_AES

namespace tiny_crypto {

#if TC_AES_SBOX_RUNTIME_TABLES
/** Build shared tables once at startup, before any thread or interrupt uses AES. */
inline void initialize_aes_sbox() noexcept
{
  ::TC_AES_init_sbox();
}
#endif

#if TC_AES_ENABLE_ECB_ENCRYPT || TC_AES_ENABLE_ECB_DECRYPT
/** Single-block transform with only the expanded schedule in memory.
 * Each operation replaces exactly one block. Use a mode for messages. */
class AESBlockKey {
  ::TC_AES_key_ctx key_{};

public:
  AESBlockKey() noexcept = default;
  AESBlockKey(const AESBlockKey&) = delete;
  AESBlockKey& operator=(const AESBlockKey&) = delete;
  ~AESBlockKey() noexcept
  {
    clear();
  }

  /** Load the key. Check for TC_OK before using the cipher. */
  TC_CPP_NODISCARD status init(bytes key) noexcept
  {
    const status rc = ::TC_AES_key_init(&key_, key);
    if (rc != TC_OK)
      clear();
    return rc;
  }
  /** Wipe a key schedule. */
  void clear() noexcept
  {
    ::TC_AES_key_ctx_clear(&key_);
  }
#if TC_AES_ENABLE_ECB_ENCRYPT
  /** Encrypt one 16-byte block in place. Use a message mode for longer inputs. */
  TC_CPP_NODISCARD status encrypt(uint8_t (&block)[TC_AES_BLOCKLEN]) const noexcept
  {
    return ::TC_AES_ECB_encrypt(&key_, {block, sizeof block});
  }
#endif
#if TC_AES_ENABLE_ECB_DECRYPT
  /** Decrypt one 16-byte block in place. Use a message mode for longer inputs. */
  TC_CPP_NODISCARD status decrypt(uint8_t (&block)[TC_AES_BLOCKLEN]) const noexcept
  {
    return ::TC_AES_ECB_decrypt(&key_, {block, sizeof block});
  }
#endif
};
#endif

/** AES block cipher for the configured TC_AES_KEYLEN. Keys and IVs are borrowed
 * spans that must stay disjoint from the object. A wrong key or IV length
 * returns TC_ERROR and clears the object, as does any other init failure.
 * Later cipher calls then return TC_ERROR until the next successful init.
 * Mode calls transform data in place under the rules of aes.h. The destructor
 * clears the context. */
class AES {
public:
  AES() noexcept = default;
  ~AES() noexcept
  {
    TC_AES_ctx_clear(&ctx_);
  }
  AES(const AES&) = delete;
  AES& operator=(const AES&) = delete;

  /** Load the key. Check for TC_OK before using the cipher. */
  TC_CPP_NODISCARD TC_status init(bytes key) noexcept
  {
    if (key.length != TC_AES_KEYLEN) {
      TC_AES_ctx_clear(&ctx_);
      return TC_ERROR;
    }
    return TC_AES_init(&ctx_, TC_bytes{key.data, TC_AES_KEYLEN});
  }
  /** Load the key. Check for TC_OK before using the cipher. */
  template <size_t N> TC_CPP_NODISCARD TC_status init(const uint8_t (&key)[N]) noexcept
  {
    return init(bytes{key, N});
  }

#if TC_AES_PUBLIC_CBC || TC_AES_ENABLE_CTR || TC_AES_ENABLE_OFB
  /** Key the object and load the first IV of TC_AES_BLOCKLEN bytes. */
  TC_CPP_NODISCARD TC_status init(bytes key, bytes iv) noexcept
  {
    if (key.length != TC_AES_KEYLEN || iv.length != TC_AES_BLOCKLEN) {
      TC_AES_ctx_clear(&ctx_);
      return TC_ERROR;
    }
    TC_status rc = TC_AES_init(&ctx_, TC_bytes{key.data, TC_AES_KEYLEN});
    if (rc == TC_OK)
      rc = TC_AES_set_iv(&ctx_, TC_bytes{iv.data, TC_AES_BLOCKLEN});
    if (rc != TC_OK)
      TC_AES_ctx_clear(&ctx_);
    return rc;
  }
  /** Load the key and initialization vector. Check for TC_OK before using the cipher. */
  template <size_t N>
  TC_CPP_NODISCARD TC_status init(const uint8_t (&key)[N],
                                  const uint8_t (&iv)[TC_AES_BLOCKLEN]) noexcept
  {
    return init(bytes{key, N}, bytes{iv, TC_AES_BLOCKLEN});
  }
  /** Start a new message. A wrong length returns TC_ERROR and keeps the key. */
  TC_CPP_NODISCARD TC_status set_iv(bytes iv) noexcept
  {
    return iv.length == TC_AES_BLOCKLEN ? TC_AES_set_iv(&ctx_, TC_bytes{iv.data, TC_AES_BLOCKLEN})
                                        : TC_ERROR;
  }
  /** Supply one block before processing a new message. Subsequent updates continue the same
   * stream. */
  TC_CPP_NODISCARD TC_status set_iv(const uint8_t (&iv)[TC_AES_BLOCKLEN]) noexcept
  {
    return set_iv(bytes{iv, TC_AES_BLOCKLEN});
  }
#endif

#if TC_AES_ENABLE_ECB_ENCRYPT
  /** Encrypt one 16-byte block in place. Use a message mode for longer inputs. */
  TC_CPP_NODISCARD TC_status encrypt_ecb(buffer block) const noexcept
  {
    return TC_AES_ECB_encrypt(&ctx_.key, block);
  }
  /** Encrypt one 16-byte block in place. Use a message mode for longer inputs. */
  template <size_t N> TC_CPP_NODISCARD TC_status encrypt_ecb(uint8_t (&block)[N]) const noexcept
  {
    return encrypt_ecb(buffer{block, N});
  }
#endif
#if TC_AES_ENABLE_ECB_DECRYPT
  /** Decrypt one 16-byte block in place. Use a message mode for longer inputs. */
  TC_CPP_NODISCARD TC_status decrypt_ecb(buffer block) const noexcept
  {
    return TC_AES_ECB_decrypt(&ctx_.key, block);
  }
  /** Decrypt one 16-byte block in place. Use a message mode for longer inputs. */
  template <size_t N> TC_CPP_NODISCARD TC_status decrypt_ecb(uint8_t (&block)[N]) const noexcept
  {
    return decrypt_ecb(buffer{block, N});
  }
#endif
#if TC_AES_ENABLE_CBC_ENCRYPT
  /** Encrypt whole 16-byte blocks in place. The IV advances between calls. Handle padding
   * separately. */
  TC_CPP_NODISCARD TC_status encrypt_cbc(buffer data) noexcept
  {
    return TC_AES_CBC_encrypt(&ctx_, data);
  }
  /** Encrypt whole 16-byte blocks in place. The IV advances between calls. Handle padding
   * separately. */
  template <size_t N> TC_CPP_NODISCARD TC_status encrypt_cbc(uint8_t (&data)[N]) noexcept
  {
    return encrypt_cbc(buffer{data, N});
  }
#endif
#if TC_AES_ENABLE_CBC_DECRYPT
  /** Decrypt whole 16-byte blocks in place. The IV advances between calls. Handle padding
   * separately. */
  TC_CPP_NODISCARD TC_status decrypt_cbc(buffer data) noexcept
  {
    return TC_AES_CBC_decrypt(&ctx_, data);
  }
  /** Decrypt whole 16-byte blocks in place. The IV advances between calls. Handle padding
   * separately. */
  template <size_t N> TC_CPP_NODISCARD TC_status decrypt_cbc(uint8_t (&data)[N]) noexcept
  {
    return decrypt_cbc(buffer{data, N});
  }
#endif
#if TC_AES_ENABLE_CTR
  /** XOR the next portion of the keystream in place. Never reuse an initial value with the
   * same key. */
  TC_CPP_NODISCARD TC_status xcrypt_ctr(buffer data) noexcept
  {
    return TC_AES_CTR_crypt(&ctx_, data);
  }
  /** XOR the next portion of the keystream in place. Never reuse an initial value with the
   * same key. */
  template <size_t N> TC_CPP_NODISCARD TC_status xcrypt_ctr(uint8_t (&data)[N]) noexcept
  {
    return xcrypt_ctr(buffer{data, N});
  }
#endif
#if TC_AES_ENABLE_OFB
  /** XOR the next portion of the keystream in place. Never reuse an initial value with the
   * same key. */
  TC_CPP_NODISCARD TC_status xcrypt_ofb(buffer data) noexcept
  {
    return TC_AES_OFB_crypt(&ctx_, data);
  }
  /** XOR the next portion of the keystream in place. Never reuse an initial value with the
   * same key. */
  template <size_t N> TC_CPP_NODISCARD TC_status xcrypt_ofb(uint8_t (&data)[N]) noexcept
  {
    return xcrypt_ofb(buffer{data, N});
  }
#endif

  /** Wipe an AES context, including the IV and streaming state. */
  void clear() noexcept
  {
    TC_AES_ctx_clear(&ctx_);
  }
  /** Borrow the internal context. The wrapper owns the storage and clears it on destruction. */
  const TC_AES_ctx& get_c_ctx() const noexcept
  {
    return ctx_;
  }

private:
  TC_AES_ctx ctx_{};
};

#if TC_AES_ENABLE_GCM && TC_AES_GCM_SEAL_STREAM_MASK
/** Streaming GCM encryption (SP 800-38D). init takes a key of a configured seal width
 * as a span or an array and fixes the tag length. A wrong key length or any
 * other init failure clears the object. Supply all AAD before the first
 * encrypt_update, which encrypts data in place. encrypt_finish writes exactly
 * tag_length() bytes and consumes the key. Decrypt with the one-shot gcm_decrypt, which verifies
 * the tag before it releases plaintext. clear and the destructor wipe the key
 * schedule and the authentication state. */
class GCM {
public:
  GCM() noexcept = default;
  ~GCM() noexcept
  {
    TC_AES_GCM_ctx_clear(&ctx_);
  }
  GCM(const GCM&) = delete;
  GCM& operator=(const GCM&) = delete;

  /** tag_len is 12..16 bytes. */
  TC_CPP_NODISCARD TC_status init(bytes key, bytes iv, size_t tag_len = TC_AES_BLOCKLEN) noexcept
  {
    return TC_AES_GCM_init(&ctx_, key, iv, tag_len);
  }
  /** Start GCM encryption with a fresh IV for this key. Supply associated data before the
   * first plaintext fragment. */
  template <size_t N>
  TC_CPP_NODISCARD TC_status init(const uint8_t (&key)[N], bytes iv,
                                  size_t tag_len = TC_AES_BLOCKLEN) noexcept
  {
    return init(bytes{key, N}, iv, tag_len);
  }
  /** tag_len is 4 or 8 bytes under the SP 800-38D Appendix C packet limits. */
  TC_CPP_NODISCARD TC_status init_short_tag(bytes key, bytes iv, size_t tag_len) noexcept
  {
    return TC_AES_GCM_init_short_tag(&ctx_, key, iv, tag_len);
  }
  /** Start a GCM message under the short-tag policy with a fresh IV for this key. */
  template <size_t N>
  TC_CPP_NODISCARD TC_status init_short_tag(const uint8_t (&key)[N], bytes iv,
                                            size_t tag_len) noexcept
  {
    return init_short_tag(bytes{key, N}, iv, tag_len);
  }
  /** aad_update absorbs AAD, and encrypt_update encrypts buf in place and absorbs the
   * ciphertext. Supply all AAD first. */
  TC_CPP_NODISCARD TC_status aad_update(bytes aad) noexcept
  {
    return TC_AES_GCM_aad_update(&ctx_, TC_bytes{aad.data, aad.length});
  }
  /** Encrypt the next plaintext fragment in place. Supply all associated data before the
   * first nonempty fragment. */
  TC_CPP_NODISCARD TC_status encrypt_update(buffer data) noexcept
  {
    return TC_AES_GCM_encrypt_update(&ctx_, data);
  }
  /** Encrypt another GCM fragment in place after supplying all associated data. */
  template <size_t N> TC_CPP_NODISCARD TC_status encrypt_update(uint8_t (&data)[N]) noexcept
  {
    return encrypt_update(buffer{data, N});
  }
  /** Writes tag_length() bytes. A smaller capacity returns TC_ERROR and
   * preserves the state and output. */
  TC_CPP_NODISCARD TC_status encrypt_finish(buffer tag) noexcept
  {
    return TC_AES_GCM_encrypt_finish(&ctx_, tag);
  }
  /** Write the GCM tag after all plaintext fragments. Supply the length selected at
   * initialization. */
  template <size_t N> TC_CPP_NODISCARD TC_status encrypt_finish(uint8_t (&tag)[N]) noexcept
  {
    return encrypt_finish(buffer{tag, N});
  }
  /** Return the authentication tag length in bytes selected at initialization. */
  TC_CPP_NODISCARD size_t tag_length() const noexcept
  {
    return ctx_.tag_len;
  }
  /** Wipe the key schedule, hash subkey and authentication state. */
  void clear() noexcept
  {
    TC_AES_GCM_ctx_clear(&ctx_);
  }
  /** Borrow the internal context. The wrapper owns the storage and clears it on destruction. */
  const TC_AES_GCM_ctx& get_c_ctx() const noexcept
  {
    return ctx_;
  }

private:
  TC_AES_GCM_ctx ctx_{};
};
#endif

#if TC_AES_ENABLE_CMAC
/* One-shot AES-CMAC (SP 800-38B) over a key of a configured width. aes_cmac
 * writes tag.capacity bytes, from TC_MIN_TAG_LEN to TC_AES_CMAC_TAG_MAX, and
 * verify compares tag.length bytes in constant time. The _short_tag forms take
 * 1..TC_MIN_TAG_LEN - 1 bytes. Status values follow TC_AES_CMAC and
 * TC_AES_CMAC_verify. A wrong key length returns TC_ERROR, and every argument
 * error leaves the tag unchanged. */
#if TC_AES_CMAC_GENERATE_ONESHOT_MASK
/** One-shot AES-CMAC (SP 800-38B section 6.2) over a key of a configured width. tag_len must
 * be in TC_MIN_TAG_LEN..TC_AES_CMAC_TAG_MAX. */
TC_CPP_NODISCARD inline TC_status aes_cmac(bytes key, bytes message, buffer tag) noexcept
{
  return TC_AES_CMAC(key, message, tag);
}
#endif
#if TC_AES_CMAC_VERIFY_MASK
/** Recompute the CMAC and compare tag_len bytes in constant time (SP 800-38B section 6.3),
 * with the same length range as TC_AES_CMAC. @return TC_OK when the tag matches, TC_MISMATCH
 * when it differs, or         TC_ERROR as for TC_AES_CMAC. */
TC_CPP_NODISCARD inline TC_status aes_cmac_verify(bytes key, bytes message, bytes tag) noexcept
{
  return TC_AES_CMAC_verify(key, message, tag);
}
#endif
#if TC_AES_CMAC_GENERATE_ONESHOT_MASK
/** Short-tag AES-CMAC and verify. tag_len must be in 1..TC_MIN_TAG_LEN - 1. Use them only
 * when the protocol fixes the short tag and limits failed verifications for the key (SP
 * 800-38B Appendix A.2). */
TC_CPP_NODISCARD inline TC_status aes_cmac_short_tag(bytes key, bytes message, buffer tag) noexcept
{
  return TC_AES_CMAC_short_tag(key, message, tag);
}
#endif
#if TC_AES_CMAC_VERIFY_MASK
/** Compare a truncated CMAC using the short-tag policy. Fix the expected length in the
 * protocol. */
TC_CPP_NODISCARD inline TC_status aes_cmac_verify_short_tag(bytes key, bytes message,
                                                            bytes tag) noexcept
{
  return TC_AES_CMAC_verify_short_tag(key, message, tag);
}
#endif

#if TC_AES_CMAC_GENERATE_STREAM_MASK
/** Streaming AES-CMAC. init takes a key of a configured width. finish writes the
 * full TC_AES_CMAC_TAG_MAX-byte tag and consumes the key. A failed init, a
 * finish and clear leave the object unkeyed, and update and finish then
 * return TC_ERROR until the next successful init. Compare a received tag with
 * aes_cmac_verify or tiny_crypto::ct_equal. The destructor clears the
 * context. */
class AESCMAC {
public:
  static const size_t tag_size = TC_AES_CMAC_TAG_MAX;

  AESCMAC() noexcept = default;
  ~AESCMAC() noexcept
  {
    TC_AES_CMAC_ctx_clear(&ctx_);
  }
  AESCMAC(const AESCMAC&) = delete;
  AESCMAC& operator=(const AESCMAC&) = delete;

  /** Initialize the MAC with the supplied key before processing message fragments. */
  TC_CPP_NODISCARD TC_status init(bytes key) noexcept
  {
    const TC_status rc = TC_AES_CMAC_init(&ctx_, key);
    if (rc != TC_OK)
      TC_AES_CMAC_ctx_clear(&ctx_);
    return rc;
  }
  /** Initialize the MAC with the supplied key before processing message fragments. */
  template <size_t N> TC_CPP_NODISCARD TC_status init(const uint8_t (&key)[N]) noexcept
  {
    return init(bytes{key, N});
  }
  /** Supply a locally established chaining value before the first update.
   * Use separate keys for encryption and CMAC. See docs/api.md, Chained CMAC. */
  TC_CPP_NODISCARD TC_status set_iv(bytes iv) noexcept
  {
    return ::TC_AES_CMAC_set_iv(&ctx_, iv);
  }
  /** Append another message fragment in order. Keep input separate from the active context. */
  TC_CPP_NODISCARD TC_status update(bytes data) noexcept
  {
    return TC_AES_CMAC_update(&ctx_, TC_bytes{data.data, data.length});
  }
  /** Append another message fragment in order. Keep input separate from the active context. */
  template <size_t N> TC_CPP_NODISCARD TC_status update(const uint8_t (&data)[N]) noexcept
  {
    return update(bytes{data, N});
  }
  /** Finish the message and write the CMAC tag to a separate output buffer. */
  TC_CPP_NODISCARD TC_status finish(uint8_t (&tag)[TC_AES_CMAC_TAG_MAX]) noexcept
  {
    return TC_AES_CMAC_final(&ctx_, TC_buffer{tag, TC_AES_CMAC_TAG_MAX});
  }
  /** Wipe the AES CMAC state before releasing or reusing its storage. */
  void clear() noexcept
  {
    TC_AES_CMAC_ctx_clear(&ctx_);
  }

private:
  TC_AES_CMAC_ctx ctx_{};
};
#endif
#endif

/* One-shot AEAD key lengths follow the C operation's configured widths.
 * SIV takes a key bundle twice the selected AES key length. The C functions
 * check lengths and apply the output rules in aes.h. */
#if TC_AES_ENABLE_GCM && TC_AES_GCM_SEAL_ONESHOT_MASK
/** Encrypt and authenticate one message. Supply a unique nonce for this key and keep the tag
 * with the ciphertext. */
TC_CPP_NODISCARD inline TC_status gcm_encrypt(bytes key, bytes iv, bytes aad, bytes plaintext,
                                              buffer ciphertext, buffer tag) noexcept
{
  return TC_AES_GCM_encrypt(key, iv, aad, plaintext, ciphertext, tag);
}
#endif
#if TC_AES_ENABLE_GCM && TC_AES_GCM_OPEN_MASK
/** Verify the GCM tag with the original IV and associated data. Use plaintext only on TC_OK. */
TC_CPP_NODISCARD inline TC_status gcm_decrypt(bytes key, bytes iv, bytes aad, bytes ciphertext,
                                              bytes tag, buffer plaintext) noexcept
{
  return TC_AES_GCM_decrypt(key, iv, aad, ciphertext, tag, plaintext);
}
#endif
#if TC_AES_ENABLE_GCM && TC_AES_GCM_SEAL_ONESHOT_MASK
/** Encrypt and authenticate a message with AES-GCM under the explicit short-tag policy. Use a
 * fresh nonce for each message under the same key. */
TC_CPP_NODISCARD inline TC_status gcm_encrypt_short_tag(bytes key, bytes iv, bytes aad,
                                                        bytes plaintext, buffer ciphertext,
                                                        buffer tag) noexcept
{
  return TC_AES_GCM_encrypt_short_tag(key, iv, aad, plaintext, ciphertext, tag);
}
#endif
#if TC_AES_ENABLE_GCM && TC_AES_GCM_OPEN_MASK
/** Authenticate and decrypt a message with AES-GCM under the explicit short-tag policy. Use
 * plaintext only on TC_OK. */
TC_CPP_NODISCARD inline TC_status gcm_decrypt_short_tag(bytes key, bytes iv, bytes aad,
                                                        bytes ciphertext, bytes tag,
                                                        buffer plaintext) noexcept
{
  return TC_AES_GCM_decrypt_short_tag(key, iv, aad, ciphertext, tag, plaintext);
}
#endif

#if TC_AES_ENABLE_CCM
#if TC_AES_CCM_SEAL_MASK
/** Encrypt and authenticate one message. Supply a unique nonce for this key and keep the tag
 * with the ciphertext. */
TC_CPP_NODISCARD inline TC_status ccm_encrypt(bytes key, bytes nonce, bytes aad, bytes plaintext,
                                              buffer ciphertext, buffer tag) noexcept
{
  return TC_AES_CCM_encrypt(key, nonce, aad, plaintext, ciphertext, tag);
}
#endif
#if TC_AES_CCM_OPEN_MASK
/** Authenticate and decrypt a message with AES-CCM. Use plaintext only on TC_OK. */
TC_CPP_NODISCARD inline TC_status ccm_decrypt(bytes key, bytes nonce, bytes aad, bytes ciphertext,
                                              bytes tag, buffer plaintext) noexcept
{
  return TC_AES_CCM_decrypt(key, nonce, aad, ciphertext, tag, plaintext);
}
#endif
#if TC_AES_CCM_SEAL_MASK
/** Encrypt and authenticate a message with AES-CCM under the explicit short-tag policy. Use a
 * fresh nonce for each message under the same key. */
TC_CPP_NODISCARD inline TC_status ccm_encrypt_short_tag(bytes key, bytes nonce, bytes aad,
                                                        bytes plaintext, buffer ciphertext,
                                                        buffer tag) noexcept
{
  return TC_AES_CCM_encrypt_short_tag(key, nonce, aad, plaintext, ciphertext, tag);
}
#endif
#if TC_AES_CCM_OPEN_MASK
/** Authenticate and decrypt a message with AES-CCM under the explicit short-tag policy. Use
 * plaintext only on TC_OK. */
TC_CPP_NODISCARD inline TC_status ccm_decrypt_short_tag(bytes key, bytes nonce, bytes aad,
                                                        bytes ciphertext, bytes tag,
                                                        buffer plaintext) noexcept
{
  return TC_AES_CCM_decrypt_short_tag(key, nonce, aad, ciphertext, tag, plaintext);
}
#endif
#endif

#if TC_AES_ENABLE_EAX
#if TC_AES_EAX_SEAL_MASK
/** Encrypt and authenticate one message. Supply a unique nonce for this key and keep the tag
 * with the ciphertext. */
TC_CPP_NODISCARD inline TC_status eax_encrypt(bytes key, bytes nonce, bytes aad, bytes plaintext,
                                              buffer ciphertext, buffer tag) noexcept
{
  return TC_AES_EAX_encrypt(key, nonce, aad, plaintext, ciphertext, tag);
}
#endif
#if TC_AES_EAX_OPEN_MASK
/** Authenticate and decrypt a message with AES-EAX. Use plaintext only on TC_OK. */
TC_CPP_NODISCARD inline TC_status eax_decrypt(bytes key, bytes nonce, bytes aad, bytes ciphertext,
                                              bytes tag, buffer plaintext) noexcept
{
  return TC_AES_EAX_decrypt(key, nonce, aad, ciphertext, tag, plaintext);
}
#endif
#if TC_AES_EAX_SEAL_MASK
/** Encrypt and authenticate a message with AES-EAX under the explicit short-tag policy. Use a
 * fresh nonce for each message under the same key. */
TC_CPP_NODISCARD inline TC_status eax_encrypt_short_tag(bytes key, bytes nonce, bytes aad,
                                                        bytes plaintext, buffer ciphertext,
                                                        buffer tag) noexcept
{
  return TC_AES_EAX_encrypt_short_tag(key, nonce, aad, plaintext, ciphertext, tag);
}
#endif
#if TC_AES_EAX_OPEN_MASK
/** Authenticate and decrypt a message with AES-EAX under the explicit short-tag policy. Use
 * plaintext only on TC_OK. */
TC_CPP_NODISCARD inline TC_status eax_decrypt_short_tag(bytes key, bytes nonce, bytes aad,
                                                        bytes ciphertext, bytes tag,
                                                        buffer plaintext) noexcept
{
  return TC_AES_EAX_decrypt_short_tag(key, nonce, aad, ciphertext, tag, plaintext);
}
#endif
#endif

#if TC_AES_ENABLE_EAX_PRIME
#if TC_AES_EAX_PRIME_SEAL_MASK
/** Seal an ANSI C12.22 message, authenticating the cleartext and writing a four-byte tag. */
TC_CPP_NODISCARD inline TC_status
eax_prime_encrypt(bytes key, bytes cleartext, bytes plaintext, buffer ciphertext,
                  uint8_t (&tag)[TC_AES_EAX_PRIME_TAG_LEN]) noexcept
{
  return TC_AES_EAX_PRIME_encrypt(key, cleartext, plaintext, ciphertext,
                                  TC_buffer{tag, TC_AES_EAX_PRIME_TAG_LEN});
}
#endif
#if TC_AES_EAX_PRIME_OPEN_MASK
/** Verify the four-byte EAX prime tag with the original cleartext and ciphertext. Consume
 * plaintext only on TC_OK. */
TC_CPP_NODISCARD inline TC_status eax_prime_decrypt(bytes key, bytes cleartext, bytes ciphertext,
                                                    const uint8_t (&tag)[TC_AES_EAX_PRIME_TAG_LEN],
                                                    buffer plaintext) noexcept
{
  return TC_AES_EAX_PRIME_decrypt(key, cleartext, ciphertext,
                                  TC_bytes{tag, TC_AES_EAX_PRIME_TAG_LEN}, plaintext);
}
#endif
#endif

#if TC_AES_SIV_SEAL_MASK
/** Seal one message with an ordered list of associated data strings. Keep the synthetic IV
 * and ciphertext together. */
TC_CPP_NODISCARD inline TC_status siv_encrypt(bytes key, const bytes* ad, size_t ad_count,
                                              bytes plaintext,
                                              uint8_t (&synthetic_iv)[TC_AES_SIV_V_LEN],
                                              buffer ciphertext) noexcept
{
  return TC_AES_SIV_encrypt(key, ad, ad_count, plaintext, TC_buffer{synthetic_iv, TC_AES_SIV_V_LEN},
                            ciphertext);
}
#endif
#if TC_AES_SIV_OPEN_MASK
/** Open a message with its synthetic IV and ordered associated data. Keep each associated
 * data string separate and use plaintext only on TC_OK. */
TC_CPP_NODISCARD inline TC_status siv_decrypt(bytes key, const bytes* ad, size_t ad_count,
                                              const uint8_t (&synthetic_iv)[TC_AES_SIV_V_LEN],
                                              bytes ciphertext, buffer plaintext) noexcept
{
  return TC_AES_SIV_decrypt(key, ad, ad_count, TC_bytes{synthetic_iv, TC_AES_SIV_V_LEN}, ciphertext,
                            plaintext);
}
#endif

} /* namespace tiny_crypto */

#endif
#endif /* TINY_CRYPTO_AES_HPP_ */
