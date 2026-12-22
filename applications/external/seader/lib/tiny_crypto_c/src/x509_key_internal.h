/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_X509_KEY_INTERNAL_H_
#define TC_X509_KEY_INTERNAL_H_
#include <tiny_crypto/x509.h>

/* Parse SPKI for an enclosing certificate or trust-anchor reader. */
TC_TLV_result tc_x509_subject_public_key(TC_bytes encoded, TC_X509_public_key* out);

#endif
