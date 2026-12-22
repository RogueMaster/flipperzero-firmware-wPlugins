/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_X509_REVOCATION_COVERAGE_INTERNAL_H_
#define TC_X509_REVOCATION_COVERAGE_INTERNAL_H_
#include <tiny_crypto/x509_revocation.h>

/* TC_X509_path_check_revocation with uncovered members reported. A member
 * with no accepted OCSP response and no current indexed CRL in its scope
 * gives OK with out->status UNDETERMINED and out->certificate_index naming
 * the first such member, once every other member is settled. A REVOKED member takes
 * precedence. A CRL signer without evidence is accepted, and a member whose
 * evidence relied on one counts as uncovered unless it is REVOKED. A
 * candidate CRL that is unsupported or invalid, an unsupported CRL anywhere
 * in the index and a dependency cycle keep their UNSUPPORTED or INVALID
 * result. The validation layer uses this for its revocation evidence
 * policy. */
TC_TLV_result tc_x509_path_revocation_coverage(const TC_bytes* chain, size_t count,
                                               const TC_X509_revocation_options* options,
                                               const TC_X509_revocation_workspace* workspace,
                                               size_t* work, TC_X509_revocation_report* out);
#endif
