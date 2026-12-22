/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Signer and profile policy for the credential validators. The helpers read
 * the signer certificate and set caller-owned path options before the
 * validators verify the object signature and the signer path. */
#ifndef TC_CREDENTIAL_POLICY_INTERNAL_H_
#define TC_CREDENTIAL_POLICY_INTERNAL_H_

#include <tiny_crypto/credential.h>
#include <tiny_crypto/x509_path.h>

/* Resolve the card profile. Sets *oids to the OID profile the card accepts:
 * PIV OIDs only for PIV, PIV-I OIDs for PIV-I, CIV OIDs for CIV, or PIV/TWIC
 * OIDs for TWIC Legacy and NEXGEN when TC_ENABLE_TWIC is set. Returns 1 when
 * options->certificate.purpose is empty or names a content-signing OID accepted
 * by that profile. Returns 0 for an unknown profile, NULL arguments or any
 * other requested purpose. */
int tc_credential_profile(TC_PIV_card_profile profile, const TC_validation_options* options,
                          TC_PIV_oid_profile* oids);

/* Parse a content signer certificate with storage frames and OIDs, which
 * are overwritten. Charges one work unit per certificate byte. The returned
 * view borrows certificate and stays usable after storage is reused. */
TC_TLV_result tc_credential_signer_read(TC_bytes certificate, const TC_TLV_limits* limits,
                                        const TC_X509_path_workspace* storage, size_t* work,
                                        TC_X509_certificate* out);

/* Configure policy for a parsed content signer in one extension pass. When
 * policy->purpose is empty, or the card is TWIC, the first content-signing EKU
 * in the signer becomes the purpose. purpose_oids selects the content-signing
 * OIDs matched. PIV cards require id-fpki-common-piv-contentSigning. PIV-I
 * cards require id-fpki-certpcy-pivi-contentSigning or
 * id-fpki-common-pivi-contentSigning unless policy->initial_policies is already
 * supplied. PIV, PIV-I, and CIV reject signers that expire before
 * card_expiration when it is non-NULL. Every profile requires digitalSignature
 * keyUsage and a present EKU with anyExtendedKeyUsage inhibited.
 *
 * The scan charges the extension bytes, one unit per extension and the value
 * bytes of certificatePolicies and EKU. Exhaustion returns TC_TLV_LIMIT.
 * storage OIDs are overwritten. policy->purpose borrows signer bytes and
 * policy->initial_policies borrows static data. policy changes only on
 * TC_TLV_OK. Returns TC_TLV_INVALID when the signer lacks the required EKU or
 * policy. */
TC_TLV_result tc_credential_signer_policy(const TC_X509_certificate* signer,
                                          TC_PIV_card_profile profile,
                                          TC_PIV_oid_profile purpose_oids,
                                          const TC_X509_time* card_expiration,
                                          TC_X509_path_options* policy,
                                          const TC_X509_path_workspace* storage, size_t* work);

/* Compare a CHUID expiration date (YYYYMMDD) with at. The card is valid
 * through 23:59:59 UTC on that day, so *valid is 1 when at is on or before
 * that time. Returns TC_TLV_ARGUMENT for NULL arguments or a length other
 * than 8, and TC_TLV_INVALID for an invalid Gregorian calendar date.
 * *valid changes only on TC_TLV_OK. */
TC_TLV_result tc_credential_chuid_expiration_check(TC_bytes expiration, const TC_X509_time* at,
                                                   int* valid);

/* Reject an embedded biometric signer that uses the CHUID key. */
TC_TLV_result tc_piv_biometric_signer_distinct(const TC_X509_public_key* embedded,
                                               const TC_X509_public_key* chuid, size_t* work);
#if TC_ENABLE_PIV_CARD_CHECK
/* The group was resolved by walking the same validated mapping. */
TC_credential_status tc_piv_security_digest_check_group(const TC_PIV_security_map* map,
                                                        const TC_PIV_security_data* object,
                                                        size_t* work, unsigned group);
#endif

#endif
