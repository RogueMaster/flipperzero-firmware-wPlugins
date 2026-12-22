/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* Borrowed DER readers. Contracts and status codes follow der.h and key.h.
 * See docs/api.md and docs/der.md for contracts and encoding rules. */
#ifndef TINY_CRYPTO_DER_HPP_
#define TINY_CRYPTO_DER_HPP_

#ifndef __cplusplus
#error Do not include der.hpp in a C project, include der.h instead
#endif

#include <tiny_crypto/common.hpp>
#include <tiny_crypto/der.h>
#if TC_ENABLE_DER
#if TC_DER_OPERATIONS & (TC_DER_OP_RSA_KEY_READ | TC_DER_OP_RSA_KEY_SIGNATURE_CHECK)
#include <tiny_crypto/key.h>
#endif

namespace tiny_crypto {
namespace der {

/* Pass the complete encoding except to the contents-only readers. Keep input
 * stable while borrowed fields are in use. Outputs change only on success. */
#if TC_DER_OPERATIONS & TC_DER_OP_INTEGER
/** Preserve the sign octet. negative is 1 for negative values and 0 otherwise. */
TC_CPP_NODISCARD inline result read_integer(bytes encoded, bytes& twos_complement,
                                            int& negative) noexcept
{
  return ::TC_DER_integer(encoded, &twos_complement, &negative);
}
#endif

#if TC_DER_OPERATIONS & TC_DER_OP_POSITIVE_INTEGER
/** Return the unsigned magnitude, excluding any leading sign octet. */
TC_CPP_NODISCARD inline result read_positive_integer(bytes encoded, bytes& magnitude) noexcept
{
  return ::TC_DER_positive_integer(encoded, &magnitude);
}
#endif

#if TC_DER_OPERATIONS & TC_DER_OP_INTEGER_CONTENTS
/** Check IMPLICIT INTEGER contents (X.690 section 8.3.2) of any width or sign. Empty contents
 * and a redundant leading octet return INVALID. */
TC_CPP_NODISCARD inline result check_integer_contents(bytes contents) noexcept
{
  return ::TC_DER_integer_contents(contents);
}
#endif

#if TC_DER_OPERATIONS & TC_DER_OP_UINT32
/** Nonnegative INTEGER that fits a uint32_t. Negative values return INVALID and values above
 * UINT32_MAX return LIMIT. */
TC_CPP_NODISCARD inline result read_uint32(bytes encoded, uint32_t& out) noexcept
{
  return ::TC_DER_uint32(encoded, &out);
}
#endif

#if TC_DER_OPERATIONS & TC_DER_OP_UINT32_CONTENTS
/** Decode an IMPLICIT INTEGER from its contents octets. Negative and nonminimal values return
 * INVALID. */
TC_CPP_NODISCARD inline result read_uint32_contents(bytes contents, uint32_t& out) noexcept
{
  return ::TC_DER_uint32_contents(contents, &out);
}
#endif

#if TC_DER_OPERATIONS & TC_DER_OP_BIT_STRING
/** bits excludes the initial unused-bit count octet. */
TC_CPP_NODISCARD inline result read_bit_string(bytes encoded, bytes& bits,
                                               unsigned& unused) noexcept
{
  return ::TC_DER_bit_string(encoded, &bits, &unused);
}
#endif

#if TC_DER_OPERATIONS & TC_DER_OP_OID
/** OBJECT IDENTIFIER contents with minimal base-128 subidentifiers (X.690 section 8.19.2).
 * The contents remain encoded, so arcs of any size need no integer conversion. */
TC_CPP_NODISCARD inline result read_oid(bytes encoded, bytes& oid) noexcept
{
  return ::TC_DER_oid(encoded, &oid);
}
#endif

#if TC_DER_OPERATIONS & TC_DER_OP_OID_CONTENTS
/** Contents-only form of TC_DER_oid for an IMPLICIT-tagged OBJECT IDENTIFIER. Empty contents
 * return INVALID. */
TC_CPP_NODISCARD inline result check_oid_contents(bytes contents) noexcept
{
  return ::TC_DER_oid_contents(contents);
}
#endif

#if TC_DER_OPERATIONS & TC_DER_OP_BOOLEAN
/** BOOLEAN with one contents octet, 00 or FF (X.690 section 11.1). The output is 0 or 1. */
TC_CPP_NODISCARD inline result read_boolean(bytes encoded, int& out) noexcept
{
  return ::TC_DER_boolean(encoded, &out);
}
#endif

#if TC_DER_OPERATIONS & TC_DER_OP_NULL
/** NULL with empty contents (X.690 section 8.8.2). Has no output, so ARGUMENT reports only a
 * null pointer with a length. */
TC_CPP_NODISCARD inline result check_null(bytes encoded) noexcept
{
  return ::TC_DER_null(encoded);
}
#endif

/* Both container readers return unparsed contents. Check members and SET OF
 * ordering against the schema (X.690 section 11.6). */
#if TC_DER_OPERATIONS & TC_DER_OP_SEQUENCE
/** Borrow unparsed SEQUENCE contents (tag 0x30). The caller checks the member schema and
 * omission of DEFAULT values (X.690 section 11.5). */
TC_CPP_NODISCARD inline result read_sequence(bytes encoded, bytes& contents) noexcept
{
  return ::TC_DER_sequence(encoded, &contents);
}
#endif

#if TC_DER_OPERATIONS & TC_DER_OP_SET
/** Borrow unparsed SET contents (tag 0x31). The caller checks the schema, DEFAULT values and
 * SET OF ordering (X.690 sections 11.5 and 11.6). */
TC_CPP_NODISCARD inline result read_set(bytes encoded, bytes& contents) noexcept
{
  return ::TC_DER_set(encoded, &contents);
}
#endif

typedef ::TC_DER_algorithm algorithm;
typedef ::TC_DER_public_key public_key;
typedef ::TC_DER_private_key private_key;
typedef ::TC_DER_rsa_public_key rsa_public_key;
typedef ::TC_DER_rsa_private_key rsa_private_key;
typedef ::TC_DER_signature_pair signature_pair;

#if TC_DER_OPERATIONS & TC_DER_OP_ALGORITHM_IDENTIFIER
/** An absent parameter has an empty span. A present one includes tag and length. */
TC_CPP_NODISCARD inline result read_algorithm_identifier(bytes encoded, algorithm& out) noexcept
{
  return ::TC_DER_algorithm_identifier(encoded, &out);
}
#endif

#if TC_DER_OPERATIONS & TC_DER_OP_SUBJECT_PUBLIC_KEY
/** SubjectPublicKeyInfo (RFC 5280 section 4.1.2.7). key is the BIT STRING payload, which must
 * be nonempty with no unused bits. */
TC_CPP_NODISCARD inline result read_subject_public_key(bytes encoded, public_key& out) noexcept
{
  return ::TC_DER_subject_public_key(encoded, &out);
}
#endif

#if TC_DER_OPERATIONS & TC_DER_OP_PRIVATE_KEY_INFO
/** PKCS #8 and PKCS #1 views borrow the caller's secret storage. */
TC_CPP_NODISCARD inline result read_private_key_info(bytes encoded, private_key& out) noexcept
{
  return ::TC_DER_private_key_info(encoded, &out);
}
#endif

#if TC_DER_OPERATIONS & TC_DER_OP_RSA_PUBLIC
/** PKCS #1 RSAPublicKey (RFC 8017 appendix A.1.1) as positive, borrowed magnitudes. Zero or
 * negative components return INVALID. */
TC_CPP_NODISCARD inline result read_rsa_public(bytes encoded, rsa_public_key& out) noexcept
{
  return ::TC_DER_rsa_public(encoded, &out);
}
#endif

#if TC_DER_OPERATIONS & TC_DER_OP_RSA_PRIVATE
/** PKCS #1 two-prime RSAPrivateKey (RFC 8017 appendix A.1.2) as eight positive, borrowed
 * magnitudes. Version 1 (multi-prime) returns UNSUPPORTED. */
TC_CPP_NODISCARD inline result read_rsa_private(bytes encoded, rsa_private_key& out) noexcept
{
  return ::TC_DER_rsa_private(encoded, &out);
}
#endif

#if TC_DER_OPERATIONS & TC_DER_OP_ECDSA_SIGNATURE
/** Check the returned magnitudes against the signing curve separately. */
TC_CPP_NODISCARD inline result read_ecdsa_signature(bytes encoded, signature_pair& out) noexcept
{
  return ::TC_DER_ecdsa_signature(encoded, &out);
}
#endif

#if TC_DER_OPERATIONS & (TC_DER_OP_RSA_KEY_READ | TC_DER_OP_RSA_KEY_SIGNATURE_CHECK)
typedef ::TC_KEY_rsa_private_key rsa_private_key_info;
#endif
#if TC_DER_OPERATIONS & TC_DER_OP_RSA_KEY_READ
/** Read an RSA PKCS #8 container and its PKCS #1 components together.
 * Validate the key mathematics separately before use. */
TC_CPP_NODISCARD inline result read_rsa_private_key_info(bytes encoded,
                                                         rsa_private_key_info& out) noexcept
{
  return ::TC_KEY_rsa_private_read(encoded, &out);
}
#endif

#if TC_DER_OPERATIONS & TC_DER_OP_RSA_KEY_SIGNATURE_CHECK
/** Check the requested signature parameters against an unchanged key view. */
TC_CPP_NODISCARD inline result check_rsa_signature(const rsa_private_key_info& key,
                                                   const ::TC_signature_algorithm& scheme) noexcept
{
  return ::TC_KEY_rsa_private_signature_check(&key, &scheme);
}
#endif

} // namespace der
} // namespace tiny_crypto
#endif
#endif
