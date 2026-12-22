/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_PIV_CERTIFICATE_INTERNAL_H_
#define TC_PIV_CERTIFICATE_INTERNAL_H_
#include <tiny_crypto/piv_certificate.h>

/* Optional elements after 70 and 71. */
typedef struct {
  uint8_t intermediate_cvc; /* a 7F21 intermediate CVC may precede FE */
  uint8_t mscuid;           /* a 72 MSCUID may precede FE */
  uint8_t end_optional;     /* the container may end without FE */
} tc_piv_certificate_rules;

const tc_piv_certificate_rules* tc_piv_certificate_rules_get(TC_PIV_certificate_profile profile);
TC_TLV_result tc_piv_certificate_read(TC_bytes input, TC_PIV_certificate_profile profile,
                                      size_t max_certificate_bytes, TC_PIV_certificate* out);
#if TC_PIV_NEEDS_CARD_CRL_TARGETS
TC_TLV_result tc_piv_certificate_decode(TC_bytes container, TC_PIV_certificate_profile profile,
                                        size_t max_certificate_bytes, TC_GZIP_workspace* gzip,
                                        size_t* work, TC_buffer der, TC_PIV_certificate* out);
#endif
#endif
