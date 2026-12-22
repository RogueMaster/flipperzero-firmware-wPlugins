/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* The PIVLink card session class for piv_command.h.
 * Contracts, statuses and lifetimes follow the C header. Conventions:
 * docs/cpp.md. Library-wide contracts: docs/api.md. */
#ifndef TINY_CRYPTO_PIV_COMMAND_HPP_
#define TINY_CRYPTO_PIV_COMMAND_HPP_

#ifndef __cplusplus
#error Do not include piv_command.hpp in a C project, include piv_command.h instead
#endif

#include <tiny_crypto/apdu.hpp>
#include <tiny_crypto/common.hpp>
#include <tiny_crypto/piv_command.h>
#if TC_ENABLE_PIV_COMMAND

namespace tiny_crypto {

typedef ::TC_PIV_result piv_result;
typedef ::TC_PIV_interface piv_interface;
typedef ::TC_PIV_application_id piv_application_id;
typedef ::TC_PIV_command piv_command;
typedef ::TC_PIV_status piv_status;
typedef ::TC_PIV_link_options piv_link_options;
typedef ::TC_PIV_link_info piv_link_info;
typedef ::TC_PIV_application piv_application;
typedef ::TC_PIV_data_object piv_data_object;
typedef ::TC_PIV_reference_status piv_reference_status;

/* TC_PIV_application_read. out borrows response. */
#if TC_PIV_COMMAND_SELECTED(PIV_APPLICATION) || TC_PIV_COMMAND_SELECTED(TWIC_APPLICATION)
/** Read a SELECT response data field for the expected application (SP 800-73-5 Part 2 3.1.1
 * Tables 3 to 5, TWIC Part 2 v5 5.1.1). */
TC_CPP_NODISCARD inline TC_TLV_result piv_application_read(bytes response,
                                                           piv_application_id expected,
                                                           unsigned flags,
                                                           piv_application& out) noexcept
{
  return ::TC_PIV_application_read(response, expected, flags, &out);
}
#endif

/* TC_PIV_status_classify. */
#if TC_PIV_COMMAND_SELECTED(PIV_STATUS) || TC_PIV_COMMAND_SELECTED(TWIC_STATUS)
/** Classify sw as the answer to command on application. 6A88 is REFERENCE_NOT_FOUND except on
 * TWIC GET DATA, where it means the object is absent (TWIC Part 2 v5 5.2). 63CX on VERIFY
 * writes X to *retries when retries is non-NULL. 6300 leaves *retries unchanged, since the
 * pairing code has no counter (Part 2 footnote 7). */
TC_CPP_NODISCARD inline piv_status piv_status_classify(uint16_t sw, piv_command command,
                                                       piv_application_id application,
                                                       unsigned* retries = nullptr) noexcept
{
  return ::TC_PIV_status_classify(sw, command, application, retries);
}
#endif

#if TC_PIV_COMMAND_NEEDS_LINK
/// A card session. The destructor calls TC_PIV_link_clear, which wipes the
/// borrowed command scratch, so the scratch and the transport context must
/// outlive the object. Copying or moving would duplicate the channel state.
class PIVLink {
  ::TC_PIV_link link_;

public:
  PIVLink() noexcept : link_{}
  {}
  ~PIVLink() noexcept
  {
    clear();
  }
  PIVLink(const PIVLink&) = delete;
  PIVLink& operator=(const PIVLink&) = delete;
  PIVLink(PIVLink&&) = delete;
  PIVLink& operator=(PIVLink&&) = delete;

  /** Start a link. command_scratch holds one encoded command fragment and is wiped after
   * every transmit. SHORT needs TC_APDU_SHORT_COMMAND_MAX_BYTES. */
  TC_CPP_NODISCARD piv_result init(apdu_transport transport, const piv_link_options& options,
                                   buffer command_scratch) noexcept
  {
    return ::TC_PIV_link_init(&link_, transport, &options, command_scratch);
  }
  /** Wipe the scratch buffer and the link state, and clear a bound secure messaging session
   * and its scratch. */
  void clear() noexcept
  {
    ::TC_PIV_link_clear(&link_);
  }
#if TC_PIV_COMMAND_SELECTED(PIV_SELECT) || TC_PIV_COMMAND_SELECTED(TWIC_SELECT)
  /** SELECT the application by AID (SP 800-73-5 Part 2 3.1.1, TWIC Part 2 v5 5.1): the
   * complete PIV AID, or the 9-byte TWIC AID prefix, with Le 00. */
  TC_CPP_NODISCARD piv_result select(piv_application_id application, unsigned flags,
                                     buffer response, piv_application& out) noexcept
  {
    return ::TC_PIV_select(&link_, application, flags, response, &out);
  }
#endif
#if TC_PIV_COMMAND_SELECTED(PIV_GET_DATA) || TC_PIV_COMMAND_SELECTED(TWIC_GET_DATA)
  /** GET DATA for one tag of 1 to 3 bytes (SP 800-73-5 Part 2 3.1.2): CLA 00, INS CB, P1 P2
   * 3F FF, data 5C L tag and Ne = response_ne. */
  TC_CPP_NODISCARD piv_result get_data(bytes tag, buffer response, piv_data_object& out) noexcept
  {
    return ::TC_PIV_get_data(&link_, tag, response, &out);
  }
#endif
#if TC_PIV_COMMAND_SELECTED(VERIFY_STATUS)
  /** VERIFY without data (SP 800-73-5 Part 2 3.2.1): P1 00, no Lc, no Le. */
  TC_CPP_NODISCARD piv_result verify_status(uint8_t reference, piv_reference_status& out) noexcept
  {
    return ::TC_PIV_verify_status(&link_, reference, &out);
  }
#endif
#if TC_PIV_COMMAND_SELECTED(PIN_VERIFY)
  /** Verify the PIV PIN (80) or Global PIN (00) (SP 800-73-5 Part 2 2.4.3, 3.2.1.1). pin
   * holds 6 to 8 ASCII digits. The call first queries the retry counter. */
  TC_CPP_NODISCARD piv_result pin_verify(uint8_t reference, bytes pin, unsigned minimum_retries,
                                         piv_reference_status& out) noexcept
  {
    return ::TC_PIV_pin_verify(&link_, reference, pin, minimum_retries, &out);
  }
#endif
#if TC_PIV_COMMAND_SELECTED(LINK_STATE)
  /** Status word of the last command the card completed, as returned with TC_PIV_OK or
   * TC_PIV_CARD_STATUS. */
  TC_CPP_NODISCARD uint16_t status() const noexcept
  {
    return ::TC_PIV_link_status(&link_);
  }
#endif
#if TC_PIV_COMMAND_SELECTED(LINK_STATE)
  /** Copy the current link state into the supplied record. */
  TC_CPP_NODISCARD piv_link_info info() const noexcept
  {
    piv_link_info out{};
    ::TC_PIV_link_info_get(&link_, &out);
    return out;
  }
#endif
  // The C link, for the layers that take a TC_PIV_link pointer.
  /** Borrow the underlying C state. Keep its owner alive and respect the current operation's
   * lifetime. */
  TC_CPP_NODISCARD ::TC_PIV_link* native() noexcept
  {
    return &link_;
  }
};

#endif

} // namespace tiny_crypto
#endif
#endif
