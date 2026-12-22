/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* C++ wrappers for GlobalPlatform Secure Channel sessions. The caller owns
 * aligned session storage. Destruction wipes every initialized session.
 * Contracts: docs/api.md, docs/cpp.md, and docs/scp.md. */
#ifndef TINY_CRYPTO_SCP_HPP_
#define TINY_CRYPTO_SCP_HPP_

#ifndef __cplusplus
#error Do not include scp.hpp in a C project, include scp.h instead
#endif

#include <tiny_crypto/common.hpp>
#include <tiny_crypto/scp.h>

#if TC_ENABLE_SCP
namespace tiny_crypto {

typedef ::TC_SCP_result scp_result;
typedef ::TC_SCP03_mode scp03_mode;
typedef ::TC_SCP_command scp_command;

#if TC_SCP_ENABLE_03
namespace detail {

/** Own the binding to caller-supplied session storage. Clear it before the backing buffer
 * expires. */
class SCP03SessionStorage {
protected:
  buffer storage_{};

  SCP03SessionStorage() noexcept = default;
  ~SCP03SessionStorage() noexcept
  {
    clear();
  }
  SCP03SessionStorage(const SCP03SessionStorage&) = delete;
  SCP03SessionStorage& operator=(const SCP03SessionStorage&) = delete;

public:
  /** Opaque caller-owned session state. Query the exact size for the selected AES width. */
  TC_CPP_NODISCARD static size_t storage_size(size_t key_length) noexcept
  {
    return ::TC_SCP03_session_size(key_length);
  }
  /** Return the required alignment of the session storage in bytes. */
  TC_CPP_NODISCARD static size_t storage_alignment() noexcept
  {
    return ::TC_SCP03_session_alignment();
  }

  /** Start response authentication with the selected response security level. */
  TC_CPP_NODISCARD scp_result begin_rmac(uint8_t response_security_level) noexcept
  {
    return ::TC_SCP03_session_begin_rmac(storage_, response_security_level);
  }
  /** End response authentication for the established session. */
  TC_CPP_NODISCARD scp_result end_rmac() noexcept
  {
    return ::TC_SCP03_session_end_rmac(storage_);
  }
  /** Abort an initialized session and wipe its keys. If its header is invalid, wipe the
   * supplied storage span. */
  void abort() noexcept
  {
    ::TC_SCP03_session_abort(storage_);
  }
  /** Wipe the supplied storage span, including unused capacity. Leave a recognized session
   * for the other protocol intact. */
  void clear() noexcept
  {
    ::TC_SCP03_session_clear(storage_);
    storage_ = buffer{};
  }
};

} // namespace detail
#endif

#if TC_SCP_ENABLE_03 && TC_SCP03_ENABLE_HOST
/** Off-card SCP03 session. Storage stays borrowed until clear or destruction. */
class SCP03HostSession : private detail::SCP03SessionStorage {
public:
  using detail::SCP03SessionStorage::abort;
  using detail::SCP03SessionStorage::begin_rmac;
  using detail::SCP03SessionStorage::clear;
  using detail::SCP03SessionStorage::end_rmac;
  using detail::SCP03SessionStorage::storage_alignment;
  using detail::SCP03SessionStorage::storage_size;

  /** Verify the card cryptogram from INITIALIZE UPDATE and prepare the host for EXTERNAL
   * AUTHENTICATE. Challenges and configuration may be released after this call. */
  TC_CPP_NODISCARD scp_result begin(buffer storage, const ::TC_SCP03_configuration& configuration,
                                    ::TC_SCP03_challenges challenges,
                                    bytes card_cryptogram) noexcept
  {
    if (storage_.data != nullptr)
      return TC_SCP_INVALID;
    const scp_result rc =
        ::TC_SCP03_host_begin(storage, &configuration, challenges, card_cryptogram);
    if (rc == TC_SCP_OK)
      storage_ = storage;
    return rc;
  }
  /** Build EXTERNAL AUTHENTICATE after authenticating the card. The returned
   * command borrows output through transmission. */
  TC_CPP_NODISCARD scp_result external_authenticate(uint8_t cla, uint8_t security_level,
                                                    buffer output, scp_command& command) noexcept
  {
    return ::TC_SCP03_host_external_command(storage_, cla, security_level, output, &command);
  }
  /** Complete EXTERNAL AUTHENTICATE with the card's response status. */
  TC_CPP_NODISCARD scp_result finish_external_authentication(uint16_t status_word) noexcept
  {
    return ::TC_SCP03_host_external_finish(storage_, status_word);
  }
  /** Protect the outgoing command at the negotiated security level. Keep the resulting
   * session state for the next exchange. */
  TC_CPP_NODISCARD scp_result protect(const scp_command& command, buffer output,
                                      scp_command& protected_command, size_t& written) noexcept
  {
    return ::TC_SCP03_session_command_protect(storage_, command, output, &protected_command,
                                              &written);
  }
  /** Compute the wire Ne for the requested clear response length. */
  TC_CPP_NODISCARD scp_result protected_response_ne(uint32_t clear_ne,
                                                    uint32_t& wire_ne) const noexcept
  {
    return ::TC_SCP03_session_response_ne(storage_, clear_ne, &wire_ne);
  }

  /** Process the incoming response at the negotiated security level. Use the recovered data
   * only on success. */
  TC_CPP_NODISCARD scp_result unprotect_response(bytes protected_data, uint16_t status_word,
                                                 buffer clear_data, size_t& written) noexcept
  {
    return ::TC_SCP03_session_response_unprotect(storage_, protected_data, status_word, clear_data,
                                                 &written);
  }
};
#endif

#if TC_SCP_ENABLE_03 && TC_SCP03_ENABLE_CARD
/** On-card SCP03 session. Storage stays borrowed until clear or destruction. */
class SCP03CardSession : private detail::SCP03SessionStorage {
public:
  using detail::SCP03SessionStorage::abort;
  using detail::SCP03SessionStorage::begin_rmac;
  using detail::SCP03SessionStorage::clear;
  using detail::SCP03SessionStorage::end_rmac;
  using detail::SCP03SessionStorage::storage_alignment;
  using detail::SCP03SessionStorage::storage_size;

  /** Prepare the card's INITIALIZE UPDATE cryptogram and the matching handshake state. The
   * returned cryptogram borrows output. */
  TC_CPP_NODISCARD scp_result begin(buffer storage, const ::TC_SCP03_configuration& configuration,
                                    ::TC_SCP03_challenges challenges, buffer output,
                                    bytes& card_cryptogram) noexcept
  {
    if (storage_.data != nullptr)
      return TC_SCP_INVALID;
    const scp_result rc =
        ::TC_SCP03_card_begin(storage, &configuration, challenges, output, &card_cryptogram);
    if (rc == TC_SCP_OK)
      storage_ = storage;
    return rc;
  }
  /** Verify EXTERNAL AUTHENTICATE and activate the card session. */
  TC_CPP_NODISCARD scp_result accept_external_authentication(const scp_command& command) noexcept
  {
    return ::TC_SCP03_card_external_accept(storage_, command);
  }
  /** Process the incoming command at the negotiated security level. Use the recovered data
   * only on success. */
  TC_CPP_NODISCARD scp_result unprotect(const scp_command& protected_command, buffer clear_data,
                                        scp_command& command) noexcept
  {
    return ::TC_SCP03_session_command_unprotect(storage_, protected_command, clear_data, &command);
  }
  /** Protect the outgoing response at the negotiated security level. Keep the resulting
   * session state for the next exchange. */
  TC_CPP_NODISCARD scp_result protect_response(bytes response_data, uint16_t status_word,
                                               buffer output, size_t& written) noexcept
  {
    return ::TC_SCP03_session_response_protect(storage_, response_data, status_word, output,
                                               &written);
  }
};
#endif

#if TC_SCP_ENABLE_11
namespace detail {

/** Session bytes stay borrowed until clear or destruction. */
class SCP11SessionStorage {
protected:
  buffer storage_{};

  SCP11SessionStorage() noexcept = default;
  ~SCP11SessionStorage() noexcept
  {
    clear();
  }
  SCP11SessionStorage(const SCP11SessionStorage&) = delete;
  SCP11SessionStorage& operator=(const SCP11SessionStorage&) = delete;

  TC_CPP_NODISCARD scp_result init_storage(buffer storage, ::TC_SCP_role role, scp03_mode mode,
                                           const ::TC_SCP11_auth_parameters& parameters,
                                           const ::TC_SCP11_session_keys& keys, bytes receipt,
                                           ::TC_SCP11_command_policy policy,
                                           void* policy_context) noexcept
  {
    if (storage_.data != nullptr)
      return TC_SCP_INVALID;
    const scp_result rc =
        !policy && !policy_context && parameters.variant != TC_SCP11_C
            ? ::TC_SCP11_messaging_init(storage, role, mode, &parameters, &keys, receipt)
            : ::TC_SCP11_messaging_init_with_policy(storage, role, mode, &parameters, &keys,
                                                    receipt, policy, policy_context);
    if (rc == TC_SCP_OK)
      storage_ = storage;
    return rc;
  }

public:
  /** Allocate the queried capacity at the reported alignment before calling
   * TC_SCP11_messaging_init. A zero size means the AES width is unavailable. */
  TC_CPP_NODISCARD static size_t storage_size(size_t key_length) noexcept
  {
    return ::TC_SCP11_session_size(key_length);
  }
  /** Return the required alignment of the session storage in bytes. */
  TC_CPP_NODISCARD static size_t storage_alignment() noexcept
  {
    return ::TC_SCP11_session_alignment();
  }
  /** Query the current session before allocating an output buffer. */
  TC_CPP_NODISCARD scp_result message_capacity(::TC_SCP_message_operation operation,
                                               uint16_t status_word, size_t input_length,
                                               size_t& required) const noexcept
  {
    return ::TC_SCP11_message_capacity(storage_, operation, status_word, input_length, &required);
  }
  /** Abort an initialized session and wipe its keys. If its header is invalid, wipe the
   * supplied storage span. */
  void abort() noexcept
  {
    ::TC_SCP11_session_abort(storage_);
  }
  /** Wipe the supplied storage span, including unused capacity. Leave a recognized session
   * for the other protocol intact. */
  void clear() noexcept
  {
    ::TC_SCP11_session_clear(storage_);
    storage_ = buffer{};
  }
};

} // namespace detail

#if TC_SCP11_ENABLE_HOST
/** Host secure messaging after receipt verification. Clear before reusing the object. */
class SCP11HostSession final : public detail::SCP11SessionStorage {
public:
  /** Initialize SCP11 messaging with the established keys and receipt. Keep the aligned
   * session buffer alive. */
  TC_CPP_NODISCARD scp_result init(buffer storage, scp03_mode mode,
                                   const ::TC_SCP11_auth_parameters& parameters,
                                   const ::TC_SCP11_session_keys& keys, bytes receipt) noexcept
  {
    return init_storage(storage, TC_SCP_ROLE_HOST, mode, parameters, keys, receipt, nullptr,
                        nullptr);
  }

  /** Protect the outgoing command at the negotiated security level. Keep the resulting
   * session state for the next exchange. */
  TC_CPP_NODISCARD scp_result protect(const scp_command& command, buffer output,
                                      scp_command& protected_command, size_t& written) noexcept
  {
    return ::TC_SCP11_session_command_protect(storage_, command, output, &protected_command,
                                              &written);
  }

  /** Compute the wire Ne for the requested clear response length. */
  TC_CPP_NODISCARD scp_result protected_response_ne(uint32_t clear_ne,
                                                    uint32_t& wire_ne) const noexcept
  {
    return ::TC_SCP11_session_response_ne(storage_, clear_ne, &wire_ne);
  }

  /** Process the incoming response at the negotiated security level. Use the recovered data
   * only on success. */
  TC_CPP_NODISCARD scp_result unprotect_response(bytes protected_data, uint16_t status_word,
                                                 buffer clear_data, size_t& written) noexcept
  {
    return ::TC_SCP11_session_response_unprotect(storage_, protected_data, status_word, clear_data,
                                                 &written);
  }
};
#endif

#if TC_SCP11_ENABLE_CARD
/** Card secure messaging after generating the authentication reply.
 * SCP11c requires a policy. Its context is borrowed until clear or destruction. */
class SCP11CardSession final : public detail::SCP11SessionStorage {
public:
  /** Initialize SCP11 messaging with the established keys and receipt. Keep the aligned
   * session buffer alive. */
  TC_CPP_NODISCARD scp_result init(buffer storage, scp03_mode mode,
                                   const ::TC_SCP11_auth_parameters& parameters,
                                   const ::TC_SCP11_session_keys& keys, bytes receipt,
                                   ::TC_SCP11_command_policy policy = nullptr,
                                   void* policy_context = nullptr) noexcept
  {
    return init_storage(storage, TC_SCP_ROLE_CARD, mode, parameters, keys, receipt, policy,
                        policy_context);
  }

  /** Process the incoming command at the negotiated security level. Use the recovered data
   * only on success. */
  TC_CPP_NODISCARD scp_result unprotect(const scp_command& protected_command, buffer clear_data,
                                        scp_command& command) noexcept
  {
    return ::TC_SCP11_session_command_unprotect(storage_, protected_command, clear_data, &command);
  }

  /** Protect the outgoing response at the negotiated security level. Keep the resulting
   * session state for the next exchange. */
  TC_CPP_NODISCARD scp_result protect_response(bytes response_data, uint16_t status_word,
                                               buffer output, size_t& written) noexcept
  {
    return ::TC_SCP11_session_response_protect(storage_, response_data, status_word, output,
                                               &written);
  }
};
#endif
#endif

} // namespace tiny_crypto
#endif
#endif
