/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_PIV_CERTIFICATE_IDENTITY_INTERNAL_H_
#define TC_PIV_CERTIFICATE_IDENTITY_INTERNAL_H_
#include <tiny_crypto/piv_card.h>
#include <tiny_crypto/x509.h>

typedef struct {
  TC_bytes san, key_usage, extended_key_usage;
} tc_piv_certificate_extensions;

/* Return these extension values as borrowed DER bytes when present. */
TC_TLV_result tc_piv_certificate_extensions_read(TC_bytes encoded, const TC_TLV_limits* limits,
                                                 tc_piv_certificate_extensions* out);

/* Read the one card-authentication EKU recognized under profile.
 * The original OID contents are borrowed from encoded. */
TC_TLV_result tc_piv_card_authentication_eku(TC_bytes encoded, TC_PIV_card_profile profile,
                                             const TC_TLV_limits* limits, TC_bytes* oids,
                                             size_t capacity, TC_bytes* out);

/* Select the SAN rules for an already checked profile and key role. */
TC_TLV_result tc_piv_certificate_identifiers_read(TC_bytes san, TC_PIV_card_profile profile,
                                                  int authentication, int twic_reader,
                                                  TC_bytes card_guid, const TC_TLV_limits* limits,
                                                  TC_TLV_frames frames, size_t* work,
                                                  TC_PIV_card_identifiers* out);

TC_PIV_oid_profile tc_piv_certificate_oid_profile(TC_PIV_card_profile profile);
#endif
