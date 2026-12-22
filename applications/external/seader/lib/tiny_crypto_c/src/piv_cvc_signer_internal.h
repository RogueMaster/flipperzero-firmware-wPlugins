/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_PIV_CVC_SIGNER_INTERNAL_H_
#define TC_PIV_CVC_SIGNER_INTERNAL_H_
#include <tiny_crypto/piv_card.h>
#include <tiny_crypto/x509_path.h>

/* Apply the 5FC122 content-signing policy to an X.509 path. The returned
 * view borrows the signer DER, which stays live through path and CVC checks. */
TC_TLV_result tc_piv_cvc_signer_policy(TC_bytes signer, TC_PIV_card_profile profile,
                                       TC_X509_path_options* path,
                                       const TC_X509_path_workspace* workspace, size_t* work,
                                       TC_X509_certificate* parsed);
#endif
