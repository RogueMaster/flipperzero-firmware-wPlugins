/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_X509_SIGNATURE_INTERNAL_H_
#define TC_X509_SIGNATURE_INTERNAL_H_
#include <tiny_crypto/x509.h>

TC_X509_signature_result
tc_x509_signature_verify_digest(TC_bytes digest, const TC_signature_algorithm* algorithm,
                                TC_bytes signature, const TC_X509_public_key* issuer_key,
                                const TC_X509_signature_provider* provider, size_t* work);
TC_X509_signature_result tc_x509_signature_verify_message(
    const TC_bytes* message, size_t count, const TC_DER_algorithm* algorithm, TC_bytes signature,
    const TC_X509_public_key* issuer_key, const TC_X509_signature_provider* provider, size_t* work);
TC_X509_signature_result tc_x509_signature_verify(const TC_X509_certificate* certificate,
                                                  const TC_X509_public_key* issuer_key,
                                                  const TC_X509_signature_provider* provider,
                                                  size_t* work);

#endif
