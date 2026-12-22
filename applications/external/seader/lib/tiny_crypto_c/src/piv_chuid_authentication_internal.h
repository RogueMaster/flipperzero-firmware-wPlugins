/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_PIV_CHUID_AUTHENTICATION_INTERNAL_H_
#define TC_PIV_CHUID_AUTHENTICATION_INTERNAL_H_
#include <tiny_crypto/piv_card.h>
#include <tiny_crypto/x509_path.h>

/* Check a CHUID's expiration and bind its identifiers to the card
 * certificate. A TWIC reader can accept a certificate without a UUID. */
TC_TLV_result tc_piv_chuid_binding(TC_bytes expiration, TC_bytes fascn, TC_bytes guid,
                                   const TC_PIV_card_identifiers* card, const TC_X509_time* at,
                                   int allow_missing_uuid, size_t* work);

/* Tighten path options to the content-signing policy of the expected CHUID
 * signer. The policy retains the signer's original EKU bytes or static
 * initial policy OIDs. Keep the pinned DER stable through path validation. */
TC_TLV_result tc_piv_apply_content_signer_policy(TC_bytes signer, TC_PIV_card_profile profile,
                                                 const TC_X509_time* card_expiration,
                                                 TC_X509_path_options* path,
                                                 const TC_X509_path_workspace* workspace,
                                                 size_t* work);
#if TC_PIV_ENABLE_BIOMETRIC_EMBEDDED_SIGNER
TC_TLV_result tc_piv_apply_distinct_biometric_signer_policy(TC_bytes signer, TC_bytes chuid_signer,
                                                            TC_PIV_card_profile profile,
                                                            const TC_X509_time* card_expiration,
                                                            TC_X509_path_options* path,
                                                            const TC_X509_path_workspace* workspace,
                                                            size_t* work);
#endif
#endif
