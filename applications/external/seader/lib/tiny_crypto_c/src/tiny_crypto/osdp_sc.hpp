/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* OSDP Secure Channel sessions. Library-wide contracts: docs/api.md. */
#ifndef TINY_CRYPTO_OSDP_SC_HPP_
#define TINY_CRYPTO_OSDP_SC_HPP_

#ifndef __cplusplus
#error Do not include osdp_sc.hpp in a C project, include osdp_sc.h instead
#endif

#include <tiny_crypto/common.hpp>
#include <tiny_crypto/osdp_sc.h>

#if TC_ENABLE_OSDP_SC
namespace tiny_crypto {
/** Return the padded ciphertext length in bytes, including the empty case. */
TC_CPP_NODISCARD inline ::TC_OSDP_SC_result osdp_ciphertext_size(size_t plaintext,
                                                                 size_t& ciphertext) noexcept
{
  return ::TC_OSDP_SC_ciphertext_size(plaintext, &ciphertext);
}

namespace detail {

/** Track OSDP handshake and message authentication state for one peer. */
class OSDPSession {
protected:
  OSDPSession() noexcept = default;
  ~OSDPSession() noexcept
  {
    clear();
  }
  TC_OSDP_SC_session session_{};

public:
  OSDPSession(const OSDPSession&) = delete;
  OSDPSession& operator=(const OSDPSession&) = delete;

  /** Wipe the session. */
  void clear() noexcept
  {
    TC_OSDP_SC_clear(&session_);
  }

  /** Whether the established session is using SCBK-D for commissioning. */
  TC_CPP_NODISCARD bool uses_installation_key() const noexcept
  {
    return TC_OSDP_SC_uses_installation_key(&session_) != 0;
  }

  /** Encrypt the payload and authenticate the prefix followed by the ciphertext. */
  TC_CPP_NODISCARD TC_OSDP_SC_result seal(bytes prefix, bytes plaintext, buffer ciphertext,
                                          buffer tag) noexcept
  {
    return TC_OSDP_SC_seal(&session_, prefix, plaintext, ciphertext, tag);
  }

  /** Authenticate the prefix and ciphertext before publishing plaintext. */
  TC_CPP_NODISCARD TC_OSDP_SC_result open(bytes prefix, bytes ciphertext, bytes tag,
                                          buffer plaintext, size_t& written) noexcept
  {
    return TC_OSDP_SC_open(&session_, prefix, ciphertext, tag, plaintext, &written);
  }
};

} // namespace detail

/** ACU cryptographic state. Destruction clears session keys. */
class OSDPACUSession final : public detail::OSDPSession {
public:
  /** Start an empty ACU session with a fresh eight-byte challenge. Retain the session until
   * the PD returns its random value and proof. */
  TC_CPP_NODISCARD TC_OSDP_SC_result start(const TC_OSDP_SC_key& key, bytes random) noexcept
  {
    return TC_OSDP_SC_acu_start(&session_, &key, random);
  }

  /** Verify the PD's 16-byte proof using its eight-byte random value. On success, send the
   * 16-byte acu_proof and await the initial R-MAC. */
  TC_CPP_NODISCARD TC_OSDP_SC_result verify(bytes pd_random, bytes pd_proof,
                                            buffer acu_proof) noexcept
  {
    return TC_OSDP_SC_acu_verify(&session_, pd_random, pd_proof, acu_proof);
  }

  /** Check the 16-byte initial R-MAC from the PD. On success, the ACU can seal the first
   * command. */
  TC_CPP_NODISCARD TC_OSDP_SC_result complete(bytes initial_rmac) noexcept
  {
    return TC_OSDP_SC_acu_complete(&session_, initial_rmac);
  }
};

/** PD cryptographic state. Destruction clears session keys. */
class OSDPPDSession final : public detail::OSDPSession {
public:
  /** Start an empty PD session with the received eight-byte challenge and a fresh eight-byte
   * PD random value. Send the latter and the 16-byte pd_proof to the ACU. */
  TC_CPP_NODISCARD TC_OSDP_SC_result start(const TC_OSDP_SC_key& key, bytes acu_random,
                                           bytes pd_random, buffer pd_proof) noexcept
  {
    return TC_OSDP_SC_pd_start(&session_, &key, acu_random, pd_random, pd_proof);
  }

  /** Verify the 16-byte ACU proof. On success, send the 16-byte initial_rmac. */
  TC_CPP_NODISCARD TC_OSDP_SC_result complete(bytes acu_proof, buffer initial_rmac) noexcept
  {
    return TC_OSDP_SC_pd_complete(&session_, acu_proof, initial_rmac);
  }
};

} // namespace tiny_crypto
#endif
#endif
