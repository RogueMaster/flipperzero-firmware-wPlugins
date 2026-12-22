/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* PIV and TWIC card objects. Keep input bytes stable while any view is in use.
 * See docs/cpp-piv-objects.md and docs/api.md for policy and storage contracts. */
#ifndef TINY_CRYPTO_PIV_OBJECTS_HPP_
#define TINY_CRYPTO_PIV_OBJECTS_HPP_
#ifndef __cplusplus
#error Do not include piv_objects.hpp in a C project, include individual PIV C headers instead
#endif

#include <tiny_crypto/common.hpp>
#include <tiny_crypto/piv_biometric.h>
#include <tiny_crypto/piv_card_objects.h>
#include <tiny_crypto/piv_cbeff.h>
#include <tiny_crypto/piv_certificate.h>
#include <tiny_crypto/piv_chuid.h>
#include <tiny_crypto/piv_cms.h>
#include <tiny_crypto/piv_cvc.h>
#include <tiny_crypto/piv_discovery.h>
#include <tiny_crypto/piv_printed.h>
#include <tiny_crypto/piv_security.h>
#if TC_ENABLE_CREDENTIAL
#include <tiny_crypto/credential.h>
#endif
#if TC_PIV_SM_CORE
#include <tiny_crypto/piv_sm.hpp>
#endif
#if TC_ENABLE_PIV_SM_APDU
#include <tiny_crypto/piv_sm_apdu.hpp>
#endif

namespace tiny_crypto {
namespace piv {

#if TC_PIV_EXPOSE_DISCOVERY
/** Select the expected application and PIN policy explicitly. */
TC_CPP_NODISCARD inline result read_discovery(bytes encoded, ::TC_PIV_discovery_profile profile,
                                              ::TC_PIV_discovery& out) noexcept
{
  return ::TC_PIV_discovery_read(encoded, profile, &out);
}
#endif

#if TC_PIV_ENABLE_DISCOVERY_PIN_REFERENCE
/** Use a successful discovery result. */
TC_CPP_NODISCARD inline uint8_t pin_reference(const ::TC_PIV_discovery& discovery) noexcept
{
  return ::TC_PIV_discovery_pin_reference(&discovery);
}
#endif

#if TC_PIV_ENABLE_CCC
/** Read a Card Capability Container with or without the outer 53. */
TC_CPP_NODISCARD inline result read_ccc(bytes encoded, ::TC_PIV_container_encoding encoding,
                                        ::TC_PIV_CCC& out) noexcept
{
  return ::TC_PIV_CCC_read(encoded, encoding, &out);
}
#endif

#if TC_PIV_ENABLE_KEY_HISTORY
/** The optional off-card URL borrows encoded. */
TC_CPP_NODISCARD inline result read_key_history(bytes encoded, ::TC_PIV_container_encoding encoding,
                                                ::TC_PIV_key_history& out) noexcept
{
  return ::TC_PIV_key_history_read(encoded, encoding, &out);
}
#endif

#if TC_PIV_ENABLE_PAIRING_CODE
/** The digits borrow encoded. Wipe the source after the last use. */
TC_CPP_NODISCARD inline result
read_pairing_code(bytes encoded, ::TC_PIV_container_encoding encoding, bytes& out) noexcept
{
  return ::TC_PIV_pairing_code_read(encoded, encoding, &out);
}
#endif

#if TC_ENABLE_PIV_CHUID
/** Select signed or unsigned TWIC explicitly. Preserve both signed spans in order. */
TC_CPP_NODISCARD inline result read_chuid(bytes encoded, ::TC_PIV_CHUID_encoding encoding,
                                          ::TC_PIV_CHUID_profile profile,
                                          ::TC_PIV_CHUID& out) noexcept
{
  return ::TC_PIV_CHUID_read(encoded, encoding, profile, &out);
}
#endif

#if TC_PIV_EXPOSE_PRINTED
/** The selected profile determines the printed date format. */
TC_CPP_NODISCARD inline result read_printed(bytes encoded, ::TC_PIV_printed_encoding encoding,
                                            ::TC_PIV_printed_profile profile,
                                            ::TC_PIV_printed& out) noexcept
{
  return ::TC_PIV_printed_read(encoded, encoding, profile, &out);
}
#endif

#if TC_PIV_HAS_PRINTED_EXPIRATION
/** On OK, valid reports a matching authenticated CHUID date and an unexpired card at the UTC time. */
TC_CPP_NODISCARD inline result check_printed_expiration(const ::TC_PIV_printed& printed,
                                                        bytes chuid_expiration,
                                                        const ::TC_X509_time& at,
                                                        int& valid) noexcept
{
  return ::TC_PIV_printed_expiration_check(&printed, chuid_expiration, &at, &valid);
}
#endif

#if TC_PIV_ENABLE_CERTIFICATE_READ
/** Bound the encoded certificate in bytes. The returned value may still be compressed. */
TC_CPP_NODISCARD inline result read_certificate(bytes encoded, ::TC_PIV_certificate_profile profile,
                                                size_t max_certificate_bytes,
                                                ::TC_PIV_certificate& out) noexcept
{
  return ::TC_PIV_certificate_read(encoded, profile, max_certificate_bytes, &out);
}
#endif

#if TC_PIV_EXPOSE_CERTIFICATE_DECODE
/** Keep encoded and der disjoint and stable. Plain certificates borrow encoded,
 * decompressed certificates borrow der. Only decompression charges work. */
TC_CPP_NODISCARD inline result decode_certificate(bytes encoded,
                                                  ::TC_PIV_certificate_profile profile,
                                                  size_t max_certificate_bytes,
                                                  ::TC_GZIP_workspace& gzip, size_t& work,
                                                  buffer der, ::TC_PIV_certificate& out) noexcept
{
  return ::TC_PIV_certificate_decode(encoded, profile, max_certificate_bytes, &gzip, &work, der,
                                     &out);
}
#endif

#if TC_PIV_ENABLE_BIT_GROUP
/** Read a complete 7F61 biometric information template group. */
TC_CPP_NODISCARD inline result read_bit_group(bytes encoded, ::TC_PIV_bit_group& out) noexcept
{
  return ::TC_PIV_bit_group_read(encoded, &out);
}
#endif

#if TC_PIV_ENABLE_CBEFF_READ
/** Split the BC value into signed content, record and detached signature. */
TC_CPP_NODISCARD inline result read_cbeff(bytes encoded, ::TC_PIV_CBEFF& out) noexcept
{
  return ::TC_PIV_CBEFF_read(encoded, &out);
}
#endif

#if TC_PIV_ENABLE_CBEFF_METADATA
/** Read the complete BC value, including the record and signature. */
TC_CPP_NODISCARD inline result read_cbeff_metadata(bytes encoded,
                                                   ::TC_PIV_CBEFF_metadata& out) noexcept
{
  return ::TC_PIV_CBEFF_metadata_read(encoded, &out);
}
#endif

#if TC_PIV_ENABLE_CBEFF_FORMAT
/** Classify the metadata before selecting a record reader. */
TC_CPP_NODISCARD inline ::TC_PIV_CBEFF_format
identify_cbeff_format(const ::TC_PIV_CBEFF_metadata& metadata) noexcept
{
  return ::TC_PIV_CBEFF_format_identify(&metadata);
}
#endif

#if TC_PIV_ENABLE_FINGERPRINT
/** Pass the fingerprint template record from the CBEFF object. */
TC_CPP_NODISCARD inline result read_fingerprint(bytes encoded,
                                                ::TC_PIV_fingerprint_record& out) noexcept
{
  return ::TC_PIV_fingerprint_read(encoded, &out);
}
#endif

#if TC_PIV_EXPOSE_FACE
/** Choose PIV or TWIC face record rules at the application boundary. */
TC_CPP_NODISCARD inline result read_face(bytes encoded, ::TC_PIV_face_profile profile,
                                         ::TC_PIV_face_record& out) noexcept
{
  return ::TC_PIV_face_read(encoded, profile, &out);
}

/** The zero-based lookup rescans preceding blocks. Image data borrows the record bytes. */
TC_CPP_NODISCARD inline result read_face_image(const ::TC_PIV_face_record& record, size_t index,
                                               ::TC_PIV_face_image& out) noexcept
{
  return ::TC_PIV_face_image_read(&record, index, &out);
}
#endif

#if TC_PIV_NEEDS_CMS
/** Parse one signer with explicit envelope and OID policy. Authenticate separately. */
TC_CPP_NODISCARD inline result read_cms(bytes encoded, ::TC_PIV_CMS_kind kind,
                                        const ::TC_CMS_verification_policy& policy,
                                        const ::TC_TLV_limits& limits, ::TC_TLV_frames frames,
                                        size_t& work, ::TC_PIV_CMS_object& out) noexcept
{
  return ::TC_PIV_CMS_read(encoded, kind, &policy, &limits, frames, &work, &out);
}
#endif

#if TC_ENABLE_PIV_OBJECTS || TC_PIV_ENABLE_CMS_CHUID || TC_PIV_ENABLE_CMS_BIOMETRIC
/** Use the same kind as read_cms. Only OK writes the comparison result. */
TC_CPP_NODISCARD inline result match_cms_identifiers(const ::TC_PIV_CMS_object& object,
                                                     ::TC_PIV_CMS_kind kind, bytes fascn,
                                                     bytes uuid, const ::TC_TLV_limits& limits,
                                                     ::TC_TLV_frames frames, size_t& work,
                                                     int& matched) noexcept
{
  return ::TC_PIV_CMS_identifiers_match(&object, kind, fascn, uuid, &limits, frames, &work,
                                        &matched);
}
#endif

#if TC_PIV_ENABLE_SECURITY
/** Read the container map and opaque CMS bytes. */
TC_CPP_NODISCARD inline result read_security(bytes encoded, ::TC_PIV_security_encoding encoding,
                                             ::TC_PIV_security_object& out) noexcept
{
  return ::TC_PIV_security_read(encoded, encoding, &out);
}
#endif

#if TC_ENABLE_PIV_OBJECTS && TC_PIV_ENABLE_SECURITY
/** An absent container returns END and leaves number unchanged. */
TC_CPP_NODISCARD inline result find_security_group(const ::TC_PIV_security_object& object,
                                                   uint16_t container, unsigned& number) noexcept
{
  return ::TC_PIV_security_group_find(&object, container, &number);
}
#endif

#if TC_ENABLE_CREDENTIAL
/** Bind the signed digest map to a validated CHUID. Keep encoded bytes and
 * workspace.content unchanged while using the map. Only VALID writes out. */
TC_CPP_NODISCARD inline credential_status
authenticate_security(const ::TC_PIV_security_signature_request& request,
                      const ::TC_validation_context& context,
                      const ::TC_PIV_security_validation_workspace& workspace, size_t& work,
                      ::TC_PIV_security_map& out) noexcept
{
  return ::TC_PIV_security_authenticate(&request, &context, &workspace, &work, &out);
}

/** Supply each object's parts in hash order. An absent mapping returns UNAVAILABLE. */
TC_CPP_NODISCARD inline credential_status
check_security_digest(const ::TC_PIV_security_map& map, const ::TC_PIV_security_data& object,
                      size_t& work) noexcept
{
  return ::TC_PIV_security_digest_check(&map, &object, &work);
}
#endif

#if TC_ENABLE_PIV_CVC
/** Parse a card verifiable certificate and preserve its original signed fields. */
TC_CPP_NODISCARD inline result read_cvc(bytes encoded, ::TC_PIV_CVC& out) noexcept
{
  return ::TC_PIV_CVC_read(encoded, &out);
}
#endif

#if TC_PIV_CVC_NEEDS_VERIFY
/** Requires a trusted content signer. The provider uses separate scratch from points. */
TC_CPP_NODISCARD inline ::TC_X509_signature_result
verify_cvc_chain(const ::TC_PIV_CVC_chain_request& request, const ::TC_TLV_limits& limits,
                 const ::TC_X509_signature_provider& provider, ::TC_EC_workspace& points,
                 size_t& work, ::TC_PIV_CVC& out) noexcept
{
  return ::TC_PIV_CVC_chain_verify(&request, &limits, &provider, &points, &work, &out);
}
#endif

#if TC_PIV_SM_CORE
/** Return the padded size in bytes. An empty plaintext needs no ciphertext. */
TC_CPP_NODISCARD inline status sm_ciphertext_size(size_t plaintext, size_t& ciphertext) noexcept
{
  return ::TC_PIV_SM_ciphertext_size(plaintext, &ciphertext);
}

/** Compare the original CVC bytes to the authenticated session transcript. */
TC_CPP_NODISCARD inline bool sm_peer_matches(PIVSM& session, bytes certificate) noexcept
{
  return ::TC_PIV_SM_peer_matches(session.native(), certificate) != 0;
}
#endif

#if TC_ENABLE_PIV_SM_APDU
/** Compare against the secure session bound to this card link. */
TC_CPP_NODISCARD inline bool sm_peer_matches(PIVLink& link, bytes certificate) noexcept
{
  return ::TC_PIV_link_sm_peer_matches(link.native(), certificate) != 0;
}
#endif

} // namespace piv
} // namespace tiny_crypto
#endif
