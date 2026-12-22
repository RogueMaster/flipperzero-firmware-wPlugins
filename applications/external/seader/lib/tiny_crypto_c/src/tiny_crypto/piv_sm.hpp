/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* The PIVSM session class for piv_sm.h and piv_sm_authenticate.h.
 * Contracts, statuses and lifetimes follow the C header. Conventions:
 * docs/cpp.md. Library-wide contracts: docs/api.md. */
#ifndef TINY_CRYPTO_PIV_SM_HPP_
#define TINY_CRYPTO_PIV_SM_HPP_

#ifndef __cplusplus
#error Do not include piv_sm.hpp in a C project, include piv_sm.h instead
#endif

#include <tiny_crypto/common.hpp>
#include <tiny_crypto/piv_sm.h>
#if TC_PIV_SM_NEEDS_AUTHENTICATE
#include <tiny_crypto/piv_sm_authenticate.h>
#endif
#if TC_PIV_SM_CORE

namespace tiny_crypto {
typedef ::TC_PIV_SM_workspace piv_sm_workspace;
typedef ::TC_PIV_SM_handshake piv_sm_handshake;
typedef ::TC_PIV_SM_peer piv_sm_peer;
typedef ::TC_PIV_SM_protect_request piv_sm_protect_request;
typedef ::TC_PIV_SM_unprotect_request piv_sm_unprotect_request;
typedef ::TC_PIV_SM_suite piv_sm_suite;
#if TC_PIV_SM_NEEDS_AUTHENTICATE
typedef ::TC_PIV_SM_authentication piv_sm_authentication;
typedef ::TC_PIV_SM_authentication_workspace piv_sm_authentication_workspace;
#endif

/// Moving or copying a session could reuse its message counter.
class PIVSM {
  ::TC_PIV_SM session_;

public:
  PIVSM() noexcept : session_{}
  {}
  ~PIVSM() noexcept
  {
    clear();
  }
  PIVSM(const PIVSM&) = delete;
  PIVSM& operator=(const PIVSM&) = delete;
  PIVSM(PIVSM&&) = delete;
  PIVSM& operator=(PIVSM&&) = delete;

  /** Wipe session keys and counters and return to IDLE (SP 800-73-5 Part 2 section 4.3).
   * */
  void clear() noexcept
  {
    ::TC_PIV_SM_clear(&session_);
  }
  // The C session, for the layers that take a TC_PIV_SM pointer.
  /** Borrow the underlying C state. Keep its owner alive and respect the current operation's
   * lifetime. */
  TC_CPP_NODISCARD ::TC_PIV_SM* native() noexcept
  {
    return &session_;
  }
  /** Return the session state. */
  TC_CPP_NODISCARD TC_PIV_SM_state state() const noexcept
  {
    return ::TC_PIV_SM_get_state(&session_);
  }
  /** 1 when READY or PENDING and certificate is the exact CVC bound into the authenticated
   * key-establishment transcript, else 0. */
  TC_CPP_NODISCARD bool peer_matches(bytes certificate) const noexcept
  {
    return ::TC_PIV_SM_peer_matches(&session_, certificate) != 0;
  }
  /** Store the padded ciphertext size for plaintext_length. Padding always adds 1 to 16
   * bytes, so a multiple of 16 grows by a full block. */
  TC_CPP_NODISCARD static TC_status ciphertext_size(size_t plaintext_length,
                                                    size_t& ciphertext_length) noexcept
  {
    return ::TC_PIV_SM_ciphertext_size(plaintext_length, &ciphertext_length);
  }
  /** Start a new session and return the fields needed by a protocol handshake (SP 800-73-5
   * Part 2 section 4.1.1). random fills the ephemeral scalar. */
  TC_CPP_NODISCARD TC_status begin(piv_sm_suite suite, const uint8_t (&host_id)[8],
                                   TC_random_source random, piv_sm_handshake& handshake,
                                   piv_sm_workspace& workspace) noexcept
  {
    return ::TC_PIV_SM_begin(&session_, suite, host_id, random, &handshake, &workspace);
  }
  /** Authenticate the peer key through the application's trust workflow, then pass that key
   * and the unchanged decoded peer fields here. finish runs ECDH, the key derivation and the
   * key confirmation of SP 800-73-5 Part 2 sections 4.1.6 and 4.1.7. */
  TC_CPP_NODISCARD TC_status finish(const piv_sm_peer& peer, bytes authenticated_key,
                                    piv_sm_workspace& workspace) noexcept
  {
    return ::TC_PIV_SM_finish(&session_, &peer, authenticated_key, &workspace);
  }
#if TC_PIV_SM_NEEDS_AUTHENTICATE
  /** Authenticate the peer CVC under signer with TC_PIV_CVC_chain_verify, then complete key
   * confirmation with TC_PIV_SM_finish (SP 800-73-5 Part 2 section 4.1.1, steps H4 onward). */
  TC_CPP_NODISCARD
  credential_status authenticate_response(const piv_sm_authentication& authentication, size_t& work,
                                          piv_sm_authentication_workspace& workspace) noexcept
  {
    return ::TC_PIV_SM_authenticate_response(&session_, &authentication, &work, &workspace);
  }
#endif
  /** Encrypt plaintext and authenticate the supplied ordered spans (SP 800-73-5 Part 2
   * sections 4.2.2 to 4.2.4). The caller owns all protocol framing and places the ciphertext
   * span in authenticated where its protocol requires it. */
  TC_CPP_NODISCARD TC_status protect(const piv_sm_protect_request& request,
                                     size_t& ciphertext_length, uint8_t (&tag)[8],
                                     piv_sm_workspace& workspace) noexcept
  {
    return ::TC_PIV_SM_protect(&session_, &request, &ciphertext_length, buffer{tag, sizeof tag},
                               &workspace);
  }
  // Write at most plaintext.capacity bytes and report the count in plaintext_length.
  /** Authenticate ordered response spans, then decrypt and check padding (SP 800-73-5 Part 2
   * sections 4.2.5 and 4.2.6). Plaintext is released only after authentication. */
  TC_CPP_NODISCARD TC_status unprotect(const piv_sm_unprotect_request& request, buffer plaintext,
                                       size_t& plaintext_length,
                                       piv_sm_workspace& workspace) noexcept
  {
    return ::TC_PIV_SM_unprotect(&session_, &request, plaintext, &plaintext_length, &workspace);
  }
};
} // namespace tiny_crypto
#endif
#endif
