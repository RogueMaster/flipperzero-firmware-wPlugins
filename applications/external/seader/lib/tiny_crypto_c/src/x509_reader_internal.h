/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_X509_READER_INTERNAL_H_
#define TC_X509_READER_INTERNAL_H_
#include <tiny_crypto/x509.h>

/* Parse a complete DER Certificate for internal consumers of its fields. */
TC_TLV_result tc_x509_read(TC_bytes encoded, const TC_TLV_limits* limits,
                           const TC_X509_workspace* workspace, TC_X509_certificate* out);

/* Parse a DER Certificate whose outer element uses the given tag: 0x30 or
 * the context tag for an IMPLICIT Certificate. */
TC_TLV_result tc_x509_certificate_read(TC_bytes encoded, unsigned tag, const TC_TLV_limits* limits,
                                       const TC_X509_workspace* workspace,
                                       TC_X509_certificate* out);

/* Parse a bare DER TBSCertificate. encoded and signature stay empty.
 * signature_algorithm comes from the TBS signature field. */
TC_TLV_result tc_x509_tbs_read(TC_bytes encoded, const TC_TLV_limits* limits,
                               const TC_X509_workspace* workspace, TC_X509_certificate* out);
#endif
