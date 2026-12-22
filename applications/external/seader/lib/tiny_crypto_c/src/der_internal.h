/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_DER_INTERNAL_H_
#define TC_DER_INTERNAL_H_

#include <tiny_crypto/der.h>

#define TC_DER_SELECTED(op) (TC_DER_OPERATIONS & TC_DER_OP_##op)
#define TC_DER_NEEDS_RSA_KEY                                                                       \
  (TC_DER_SELECTED(RSA_KEY_READ) || TC_DER_SELECTED(RSA_KEY_SIGNATURE_CHECK))
#define TC_DER_NEEDS_PKI_KEY                                                                       \
  (TC_X509_KEY_NEEDED(RSA_PSS) || TC_DER_NEEDS_RSA_KEY || TC_X509_NATIVE_RSA_PSS ||                \
   TC_X509_NEEDS_CRL_PREPARE || TC_X509_NEEDS_CRL_RESOLVE || TC_CMS_HAS_STANDALONE_VERIFY)
#define TC_DER_NEEDS_PKI_TREE                                                                      \
  (TC_DER_NEEDS_PKI_KEY || TC_ENABLE_LDS || TC_CMS_NEEDS_READERS || TC_X509_NEEDS_CRL_READ ||      \
   TC_X509_NEEDS_CRL_EXTENSIONS || TC_X509_NEEDS_OCSP_PARSE)

/* Typed value readers used by schema parsers and the public DER entry points. */
TC_TLV_result tc_der_integer(TC_bytes encoded, TC_bytes* twos_complement, int* negative);
TC_TLV_result tc_der_positive_integer(TC_bytes encoded, TC_bytes* magnitude);
TC_TLV_result tc_der_integer_contents(TC_bytes contents);
TC_TLV_result tc_der_uint32(TC_bytes encoded, uint32_t* out);
TC_TLV_result tc_der_uint32_contents(TC_bytes contents, uint32_t* out);
TC_TLV_result tc_der_bit_string(TC_bytes encoded, TC_bytes* bits, unsigned* unused);
TC_TLV_result tc_der_oid(TC_bytes encoded, TC_bytes* oid);
TC_TLV_result tc_der_oid_contents(TC_bytes contents);
TC_TLV_result tc_der_boolean(TC_bytes encoded, int* out);
TC_TLV_result tc_der_null(TC_bytes encoded);
TC_TLV_result tc_der_sequence(TC_bytes encoded, TC_bytes* contents);
TC_TLV_result tc_der_algorithm_identifier(TC_bytes encoded, TC_DER_algorithm* out);
TC_TLV_result tc_der_subject_public_key(TC_bytes encoded, TC_DER_public_key* out);
TC_TLV_result tc_der_private_key_info(TC_bytes encoded, TC_DER_private_key* out);
TC_TLV_result tc_der_rsa_public(TC_bytes encoded, TC_DER_rsa_public_key* out);
TC_TLV_result tc_der_rsa_private(TC_bytes encoded, TC_DER_rsa_private_key* out);
TC_TLV_result tc_der_ecdsa_signature(TC_bytes encoded, TC_DER_signature_pair* out);

#endif
