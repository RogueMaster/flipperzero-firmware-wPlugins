/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* GlobalPlatform SCP03 primitives for callers managing their own transcript.
 * Contracts and storage lifetimes: docs/api.md and docs/cpp-scp03.md. */
#ifndef TINY_CRYPTO_SCP03_HPP_
#define TINY_CRYPTO_SCP03_HPP_
#ifndef __cplusplus
#error Do not include scp03.hpp in a C project, include scp.h instead
#endif

#include <tiny_crypto/scp.hpp>

#if TC_SCP_ENABLE_03
namespace tiny_crypto {

/** Exclusive borrow of caller-owned S-ENC, S-MAC and S-RMAC storage. Declare
 * the buffers before this guard so they remain live through destruction. */
class SCP03SessionKeys {
  ::TC_SCP03_session_keys keys_{};

public:
  SCP03SessionKeys() noexcept = default;
  ~SCP03SessionKeys() noexcept
  {
    clear();
  }
  SCP03SessionKeys(const SCP03SessionKeys&) = delete;
  SCP03SessionKeys& operator=(const SCP03SessionKeys&) = delete;
  SCP03SessionKeys(SCP03SessionKeys&&) = delete;
  SCP03SessionKeys& operator=(SCP03SessionKeys&&) = delete;

  /** Initialize three disjoint buffers of the same enabled AES width in bytes.
   * Clear the current borrow before binding another set. */
  TC_CPP_NODISCARD scp_result init(buffer encryption, buffer command_mac,
                                   buffer response_mac) noexcept
  {
    if (keys_.key_length != 0)
      return TC_SCP_INVALID;
    return ::TC_SCP03_session_keys_init(&keys_, encryption, command_mac, response_mac);
  }

  /** Inputs are borrowed for this call. Use the three outputs only on OK. */
  TC_CPP_NODISCARD scp_result derive(bytes static_encryption, bytes static_mac, scp03_mode mode,
                                     ::TC_SCP03_challenges challenges) noexcept
  {
    return ::TC_SCP03_session_keys_derive(static_encryption, static_mac, mode, challenges.host,
                                          challenges.card, &keys_);
  }

  /** Wipe all three key buffers and release them. */
  void clear() noexcept
  {
    ::TC_SCP03_session_keys_clear(&keys_);
  }
};

namespace scp03 {

/** Check the SCP03 implementation byte and whether its mode is enabled. */
TC_CPP_NODISCARD inline scp_result check_implementation(uint8_t implementation) noexcept
{
  return ::TC_SCP03_implementation_check(implementation);
}

/** Supply the incremented nonzero three-byte counter and the invoking application's AID. */
TC_CPP_NODISCARD inline scp_result
pseudorandom_card_challenge(bytes static_encryption, scp03_mode mode, bytes sequence_counter,
                            bytes application_aid, buffer output) noexcept
{
  return ::TC_SCP03_pseudorandom_card_challenge(static_encryption, mode, sequence_counter,
                                                application_aid, output);
}

#if TC_SCP03_ENABLE_HOST
/** Generate the host cryptogram using S-MAC and the negotiated challenge width. */
TC_CPP_NODISCARD inline scp_result host_cryptogram(bytes session_mac, scp03_mode mode,
                                                   ::TC_SCP03_challenges challenges,
                                                   buffer output) noexcept
{
  return ::TC_SCP03_host_cryptogram(session_mac, mode, challenges.host, challenges.card, output);
}

/** Require OK before sending the host cryptogram. */
TC_CPP_NODISCARD inline scp_result verify_card_cryptogram(bytes session_mac, scp03_mode mode,
                                                          ::TC_SCP03_challenges challenges,
                                                          bytes cryptogram) noexcept
{
  return ::TC_SCP03_card_cryptogram_verify(session_mac, mode, challenges.host, challenges.card,
                                           cryptogram);
}
#endif

#if TC_SCP03_ENABLE_CARD
/** Generate the card cryptogram for INITIALIZE UPDATE. */
TC_CPP_NODISCARD inline scp_result card_cryptogram(bytes session_mac, scp03_mode mode,
                                                   ::TC_SCP03_challenges challenges,
                                                   buffer output) noexcept
{
  return ::TC_SCP03_card_cryptogram(session_mac, mode, challenges.host, challenges.card, output);
}

/** EXTERNAL AUTHENTICATE also requires the command MAC check. */
TC_CPP_NODISCARD inline scp_result verify_host_cryptogram(bytes session_mac, scp03_mode mode,
                                                          ::TC_SCP03_challenges challenges,
                                                          bytes cryptogram) noexcept
{
  return ::TC_SCP03_host_cryptogram_verify(session_mac, mode, challenges.host, challenges.card,
                                           cryptogram);
}
#endif

/** Pass the command before appending the MAC. Both chaining values use the
 * complete 16-byte block. The separate wire MAC uses the negotiated width. */
TC_CPP_NODISCARD inline scp_result command_mac(bytes session_mac, scp03_mode mode, bytes chain,
                                               scp_command command, buffer mac,
                                               buffer next_chain) noexcept
{
  return ::TC_SCP03_command_mac(session_mac, mode, chain, command, mac, next_chain);
}

/** Use S-RMAC, the current full command chain and the response's wire data. */
TC_CPP_NODISCARD inline scp_result response_mac(bytes session_rmac, scp03_mode mode, bytes chain,
                                                bytes response, uint16_t status_word,
                                                buffer mac) noexcept
{
  return ::TC_SCP03_response_mac(session_rmac, mode, chain, response, status_word, mac);
}

/** Start the command counter at one after EXTERNAL AUTHENTICATE. Nonempty
 * input requires padding to the next AES block boundary. */
TC_CPP_NODISCARD inline scp_result encrypt_command(bytes encryption, uint32_t counter,
                                                   bytes plaintext, buffer ciphertext,
                                                   size_t& written) noexcept
{
  return ::TC_SCP03_command_encrypt(encryption, counter, plaintext, ciphertext, &written);
}

/** The response uses its command's counter with the response direction. */
TC_CPP_NODISCARD inline scp_result encrypt_response(bytes encryption, uint32_t counter,
                                                    bytes plaintext, buffer ciphertext,
                                                    size_t& written) noexcept
{
  return ::TC_SCP03_response_encrypt(encryption, counter, plaintext, ciphertext, &written);
}

/** Authenticate first. Pass the exact ciphertext length for in-place unpadding. */
TC_CPP_NODISCARD inline scp_result decrypt_command(bytes encryption, uint32_t counter,
                                                   buffer ciphertext, size_t& written) noexcept
{
  return ::TC_SCP03_command_decrypt(encryption, counter, ciphertext, &written);
}

/** Authenticate first. Only the first written bytes contain plaintext on OK. */
TC_CPP_NODISCARD inline scp_result decrypt_response(bytes encryption, uint32_t counter,
                                                    buffer ciphertext, size_t& written) noexcept
{
  return ::TC_SCP03_response_decrypt(encryption, counter, ciphertext, &written);
}

/** Query the original session storage without advancing the transcript.
 * Unprotect capacity includes padding. Only OK updates required. */
TC_CPP_NODISCARD inline scp_result message_capacity(buffer storage,
                                                    ::TC_SCP_message_operation operation,
                                                    uint16_t status_word, size_t input_length,
                                                    size_t& required) noexcept
{
  return ::TC_SCP03_message_capacity(storage, operation, status_word, input_length, &required);
}

} // namespace scp03
} // namespace tiny_crypto
#endif
#endif
