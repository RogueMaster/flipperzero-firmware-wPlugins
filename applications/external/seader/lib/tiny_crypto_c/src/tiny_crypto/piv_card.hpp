/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* PIV and TWIC certificate identifiers. The source bytes must remain
 * stable for the lifetime of all views. See piv_card.h and docs/api.md. */
#ifndef TINY_CRYPTO_PIV_CARD_HPP_
#define TINY_CRYPTO_PIV_CARD_HPP_
#ifndef __cplusplus
#error Do not include piv_card.hpp in a C project, include piv_card.h and piv_oid.h instead
#endif

#include <tiny_crypto/common.hpp>
#include <tiny_crypto/piv_card.h>
#include <tiny_crypto/piv_oid.h>

namespace tiny_crypto {
namespace piv {
#if TC_ENABLE_PIV_OIDS
/** Pass OID contents without the DER tag or length. Preserve signed bytes. */
TC_CPP_NODISCARD inline ::TC_PIV_oid identify_oid(bytes oid, ::TC_PIV_oid_profile profile) noexcept
{
  return ::TC_PIV_oid_identify(oid, profile);
}

/** Borrow the registered CIV policy OID for the lifetime of the process. */
TC_CPP_NODISCARD inline bytes civ_content_signing_policy() noexcept
{
  return ::TC_PIV_civ_content_signing_policy();
}
#endif

#if TC_ENABLE_PIV_CERTIFICATE_IDENTITY
/** Parse the requested identifiers with caller-owned X.509 scratch. */
TC_CPP_NODISCARD inline result
read_certificate_identity(const ::TC_PIV_certificate_identity_request& request,
                          const ::TC_TLV_limits& limits, const ::TC_X509_workspace& scratch,
                          size_t& work, ::TC_PIV_certificate_identity& out) noexcept
{
  return ::TC_PIV_certificate_identity_read(&request, &limits, &scratch, &work, &out);
}
#endif
} // namespace piv

#if TC_PIV_NEEDS_CARD_IDENTIFIERS
namespace piv {
/** Read the Card Authentication subjectAltName under the selected profile. */
TC_CPP_NODISCARD inline result read_card_identifiers(bytes san, ::TC_PIV_card_profile profile,
                                                     const ::TC_TLV_limits& limits,
                                                     ::TC_TLV_frames frames, size_t& work,
                                                     ::TC_PIV_card_identifiers& out) noexcept
{
  return ::TC_PIV_card_identifiers_read(san, profile, &limits, frames, &work, &out);
}

/** Read the Authentication subjectAltName against the card GUID. */
TC_CPP_NODISCARD inline result
read_authentication_identifiers(bytes san, bytes guid, const ::TC_TLV_limits& limits,
                                ::TC_TLV_frames frames, size_t& work,
                                ::TC_PIV_card_identifiers& out) noexcept
{
  return ::TC_PIV_authentication_identifiers_read(san, guid, &limits, frames, &work, &out);
}

/** Compare against CHUID fields. Only a successful call writes matched. */
TC_CPP_NODISCARD inline result match_card_identifiers(const ::TC_PIV_card_identifiers& identifiers,
                                                      bytes fascn, bytes guid, size_t& work,
                                                      int& matched) noexcept
{
  return ::TC_PIV_card_identifiers_match(&identifiers, fascn, guid, &work, &matched);
}
} // namespace piv
#endif

#if TC_PIV_NEEDS_TWIC_IDENTIFIERS
namespace twic {
/** Read the Card Authentication subjectAltName under the selected profile. */
TC_CPP_NODISCARD inline result read_card_identifiers(bytes san, ::TC_PIV_card_profile profile,
                                                     const ::TC_TLV_limits& limits,
                                                     ::TC_TLV_frames frames, size_t& work,
                                                     ::TC_PIV_card_identifiers& out) noexcept
{
  return ::TC_TWIC_card_identifiers_read(san, profile, &limits, frames, &work, &out);
}

/** Read the Authentication subjectAltName against the card GUID. */
TC_CPP_NODISCARD inline result
read_authentication_identifiers(bytes san, bytes guid, const ::TC_TLV_limits& limits,
                                ::TC_TLV_frames frames, size_t& work,
                                ::TC_PIV_card_identifiers& out) noexcept
{
  return ::TC_TWIC_authentication_identifiers_read(san, guid, &limits, frames, &work, &out);
}

/** Compare against CHUID fields. Only a successful call writes matched. */
TC_CPP_NODISCARD inline result match_card_identifiers(const ::TC_PIV_card_identifiers& identifiers,
                                                      bytes fascn, bytes guid, size_t& work,
                                                      int& matched) noexcept
{
  return ::TC_TWIC_card_identifiers_match(&identifiers, fascn, guid, &work, &matched);
}
} // namespace twic
#endif

} // namespace tiny_crypto
#endif
