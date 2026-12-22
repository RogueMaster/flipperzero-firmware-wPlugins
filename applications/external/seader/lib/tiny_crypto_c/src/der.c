/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include <tiny_crypto/common.h>
#include "tlv_internal.h"
#if TC_ENABLE_DER
#include "der_internal.h"
#include "der_bits_internal.h"
#include "internal.h"

/* Keep transitive readers private when only the enclosing format is selected. */
#define NEED_RSA_PRIVATE (TC_DER_SELECTED(RSA_PRIVATE) || TC_DER_NEEDS_RSA_KEY)
#define NEED_RSA_PUBLIC                                                                            \
  (TC_DER_SELECTED(RSA_PUBLIC) || TC_DER_NEEDS_RSA_KEY || TC_X509_KEY_NEEDED(RSA) ||               \
   TC_X509_KEY_NEEDED(RSA_PSS))
#define NEED_SIGNATURE                                                                             \
  (TC_DER_SELECTED(ECDSA_SIGNATURE) || TC_X509_NEEDS_CERTIFICATE || TC_PIV_CVC_NEEDS_READ ||       \
   (TC_ENABLE_X509_NATIVE_PROVIDER && TC_X509_NATIVE_OPERATIONS && TC_EC_VERIFY_MASK) ||           \
   (TC_SCP_ENABLE_11 && TC_EC_VERIFY_MASK))
#define NEED_PRIVATE_INFO (TC_DER_SELECTED(PRIVATE_KEY_INFO) || TC_DER_NEEDS_RSA_KEY)
#define NEED_PUBLIC_INFO                                                                           \
  (TC_DER_SELECTED(SUBJECT_PUBLIC_KEY) || TC_X509_NEEDS_CERTIFICATE || TC_PIV_CVC_NEEDS_READ ||    \
   (TC_ENABLE_X509_PUBLIC_KEY && TC_X509_PUBLIC_KEY_TYPES))
#define NEED_ALGORITHM                                                                             \
  (TC_DER_SELECTED(ALGORITHM_IDENTIFIER) || NEED_PRIVATE_INFO || NEED_PUBLIC_INFO ||               \
   TC_DER_NEEDS_PKI_KEY || TC_X509_NEEDS_OCSP_PARSE)
#define NEED_POSITIVE_PAIR (NEED_RSA_PUBLIC || NEED_SIGNATURE)
#define NEED_PAIR (NEED_POSITIVE_PAIR || NEED_ALGORITHM || NEED_PUBLIC_INFO)
#define NEED_FIELDS (NEED_PAIR || NEED_RSA_PRIVATE || NEED_PRIVATE_INFO)
#define NEED_SEQUENCE                                                                              \
  (TC_DER_SELECTED(SEQUENCE) || NEED_FIELDS || TC_DER_NEEDS_PKI_KEY || TC_X509_NEEDS_GENERAL_READER)
#define NEED_POSITIVE                                                                              \
  (TC_DER_SELECTED(POSITIVE_INTEGER) || NEED_POSITIVE_PAIR || NEED_RSA_PRIVATE ||                  \
   TC_X509_KEY_NEEDED(DSA))
#define NEED_INTEGER                                                                               \
  (TC_DER_SELECTED(INTEGER) || NEED_POSITIVE || TC_DER_NEEDS_PKI_KEY || TC_X509_NEEDS_CRL_READ ||  \
   TC_X509_NEEDS_OCSP_PARSE || TC_X509_NEEDS_CRL_EXTENSIONS)
#define NEED_UINT32                                                                                \
  (TC_DER_SELECTED(UINT32) || NEED_RSA_PRIVATE || NEED_PRIVATE_INFO ||                             \
   TC_X509_NEEDS_CERTIFICATE || TC_X509_NEEDS_CRL_READ || TC_X509_EXT_SELECTED(BASIC_CONSTRAINTS))
#define NEED_UINT32_CONTENTS                                                                       \
  (TC_DER_SELECTED(UINT32_CONTENTS) || NEED_UINT32 || TC_DER_NEEDS_PKI_TREE ||                     \
   TC_X509_EXT_SELECTED(POLICY_CONSTRAINTS) || TC_X509_NAME_SELECTED(SUBTREE_READ) ||              \
   TC_X509_NAME_SELECTED(CONSTRAINTS_CHECK))
#define NEED_INTEGER_CONTENTS                                                                      \
  (TC_DER_SELECTED(INTEGER_CONTENTS) || NEED_INTEGER || NEED_UINT32_CONTENTS ||                    \
   TC_X509_NEEDS_CERTIFICATE || TC_X509_EXT_SELECTED(AUTHORITY_KEY_ID))
#define NEED_BITS                                                                                  \
  (TC_DER_SELECTED(BIT_STRING) || NEED_PUBLIC_INFO || TC_X509_NEEDS_CERTIFICATE ||                 \
   TC_X509_NEEDS_CRL_READ || TC_X509_NEEDS_OCSP_PARSE)
#define NEED_OID                                                                                   \
  (TC_DER_SELECTED(OID) || NEED_ALGORITHM || TC_X509_KEY_NEEDED(EC) || TC_X509_NEEDS_TREE_NAME ||  \
   TC_X509_EXT_SELECTED(ITERATE) || TC_X509_EXT_SELECTED(POLICY_MAPPINGS) ||                       \
   TC_X509_EXT_SELECTED(POLICIES) || TC_X509_EXT_SELECTED(POLICY_QUALIFIERS) ||                    \
   TC_X509_EXT_SELECTED(EXTENDED_KEY_USAGE) || (TC_ENABLE_X509_NAMES && TC_X509_NAME_OPERATIONS))
#define NEED_OID_CONTENTS                                                                          \
  (TC_DER_SELECTED(OID_CONTENTS) || NEED_OID || TC_DER_NEEDS_PKI_TREE ||                           \
   TC_EAC_CVC_NEEDS_PARSING || TC_PIV_CVC_NEEDS_READ)
#define NEED_BOOLEAN                                                                               \
  (TC_DER_SELECTED(BOOLEAN) || TC_X509_NEEDS_CERTIFICATE || TC_X509_EXT_SELECTED(ITERATE) ||       \
   TC_X509_EXT_SELECTED(BASIC_CONSTRAINTS) || TC_X509_NEEDS_CRL_EXTENSIONS)
#define NEED_NULL                                                                                  \
  (TC_DER_SELECTED(NULL) || TC_DER_NEEDS_PKI_KEY || TC_PIV_CVC_NEEDS_READ ||                       \
   TC_X509_KEY_NEEDED(RSA) || TC_X509_NATIVE_SELECTED(MESSAGE))

/* A write must leave the borrowed encoding intact. */
#define OUTPUT_SEPARATE(encoded, out)                                                              \
  ((out) && tc_internal_ranges_disjoint((out), sizeof *(out), (encoded).data, (encoded).length))

/* Two outputs of one reader are each separate from the input and disjoint
 * from each other. */
#define OUTPUTS_SEPARATE(encoded, first, second)                                                   \
  (OUTPUT_SEPARATE(encoded, first) && OUTPUT_SEPARATE(encoded, second) &&                          \
   tc_internal_ranges_disjoint((first), sizeof *(first), (second), sizeof *(second)))

#if NEED_INTEGER || NEED_UINT32 || NEED_BITS || NEED_OID || NEED_BOOLEAN || NEED_NULL ||           \
    NEED_SEQUENCE || NEED_PRIVATE_INFO || TC_DER_SELECTED(SET)
static TC_TLV_result value(TC_bytes encoded, uint8_t tag, TC_bytes* out)
{
  TC_TLV_limits limits = {SIZE_MAX, SIZE_MAX, 1, 1};
  TC_TLV_element e;
  TC_TLV_result result = tc_tlv_read_definite(encoded, TC_TLV_DER, &limits, &e);
  /* Input is the complete encoding, so a truncated object is malformed. With
   * unbounded limits, LIMIT reports a tag or length field wider than this
   * build parses, which no complete in-memory encoding needs. */
  if (result == TC_TLV_MORE || result == TC_TLV_LIMIT)
    return TC_TLV_INVALID;
  if (result != TC_TLV_OK)
    return result;
  if (e.encoded.length != encoded.length || e.header.tag_length != 1 || e.header.tag[0] != tag)
    return TC_TLV_INVALID;
  *out = e.value;
  return TC_TLV_OK;
}
#endif

#if NEED_INTEGER_CONTENTS
TC_TLV_result tc_der_integer_contents(TC_bytes contents)
{
  const uint8_t* data = contents.data;
  size_t length = contents.length;
  if (!data && length)
    return TC_TLV_ARGUMENT;
  /* X.690 section 8.3.2: the first nine bits are never all zero or all one. */
  if (!length ||
      (length > 1 && ((data[0] == 0 && !(data[1] & 128)) || (data[0] == 255 && (data[1] & 128)))))
    return TC_TLV_INVALID;
  return TC_TLV_OK;
}
#endif

#if NEED_INTEGER
TC_TLV_result tc_der_integer(TC_bytes encoded, TC_bytes* out, int* negative)
{
  TC_bytes v;
  TC_TLV_result result;
  if (!OUTPUTS_SEPARATE(encoded, out, negative))
    return TC_TLV_ARGUMENT;
  result = value(encoded, 2, &v);
  if (result != TC_TLV_OK)
    return result;
  /* A sign octet is allowed only when removing it would change the sign.
   * Keep it in the returned two's-complement span. Signed data stays byte-exact. */
  result = tc_der_integer_contents(v);
  if (result != TC_TLV_OK)
    return result;
  *negative = (v.data[0] & 128) != 0;
  *out = v;
  return TC_TLV_OK;
}
#endif

#if NEED_UINT32
TC_TLV_result tc_der_uint32(TC_bytes encoded, uint32_t* out)
{
  TC_bytes v;
  TC_TLV_result result;
  if (!OUTPUT_SEPARATE(encoded, out))
    return TC_TLV_ARGUMENT;
  result = value(encoded, 2, &v);
  return result == TC_TLV_OK ? tc_der_uint32_contents(v, out) : result;
}
#endif

#if NEED_UINT32_CONTENTS
TC_TLV_result tc_der_uint32_contents(TC_bytes contents, uint32_t* out)
{
  size_t i;
  uint32_t n = 0;
  TC_TLV_result result;
  if (!OUTPUT_SEPARATE(contents, out))
    return TC_TLV_ARGUMENT;
  result = tc_der_integer_contents(contents);
  if (result != TC_TLV_OK)
    return result;
  if (contents.data[0] & 128)
    return TC_TLV_INVALID;
  for (i = 0; i < contents.length; ++i) {
    if (n > (UINT32_MAX - contents.data[i]) / 256)
      return TC_TLV_LIMIT;
    n = n * 256 + contents.data[i];
  }
  *out = n;
  return TC_TLV_OK;
}
#endif

#if NEED_BITS
TC_TLV_result tc_der_bit_string(TC_bytes encoded, TC_bytes* out, unsigned* unused)
{
  TC_bytes v;
  if (!OUTPUTS_SEPARATE(encoded, out, unused))
    return TC_TLV_ARGUMENT;
  TC_TLV_result result = value(encoded, 3, &v);
  return result == TC_TLV_OK ? tc_der_bit_string_contents(v, out, unused) : result;
}
#endif

#if NEED_OID
TC_TLV_result tc_der_oid(TC_bytes encoded, TC_bytes* out)
{
  TC_bytes v;
  TC_TLV_result result;
  if (!OUTPUT_SEPARATE(encoded, out))
    return TC_TLV_ARGUMENT;
  result = value(encoded, 6, &v);
  if (result != TC_TLV_OK)
    return result;
  result = tc_der_oid_contents(v);
  if (result != TC_TLV_OK)
    return result;
  *out = v;
  return TC_TLV_OK;
}
#endif

#if NEED_OID_CONTENTS
TC_TLV_result tc_der_oid_contents(TC_bytes contents)
{
  const uint8_t* data = contents.data;
  size_t length = contents.length;
  size_t i;
  int first = 1;
  if (!data && length)
    return TC_TLV_ARGUMENT;
  if (!length)
    return TC_TLV_INVALID;
  /* The first combined OID arc uses the same base-128 encoding as later arcs.
   * Validate the encoding. Arc values may exceed a machine integer. */
  for (i = 0; i < length; ++i) {
    if (first && data[i] == 128)
      return TC_TLV_INVALID;
    first = !(data[i] & 128);
  }
  if (!first)
    return TC_TLV_INVALID;
  return TC_TLV_OK;
}
#endif

#if NEED_BOOLEAN
TC_TLV_result tc_der_boolean(TC_bytes encoded, int* out)
{
  TC_bytes v;
  TC_TLV_result result;
  if (!OUTPUT_SEPARATE(encoded, out))
    return TC_TLV_ARGUMENT;
  result = value(encoded, 1, &v);
  if (result != TC_TLV_OK)
    return result;
  if (v.length != 1 || (v.data[0] != 0 && v.data[0] != 255))
    return TC_TLV_INVALID;
  *out = v.data[0] != 0;
  return TC_TLV_OK;
}
#endif

#if NEED_NULL
TC_TLV_result tc_der_null(TC_bytes encoded)
{
  TC_bytes v;
  TC_TLV_result result = value(encoded, 5, &v);
  return result != TC_TLV_OK ? result : v.length ? TC_TLV_INVALID : TC_TLV_OK;
}
#endif
#if NEED_SEQUENCE
TC_TLV_result tc_der_sequence(TC_bytes encoded, TC_bytes* out)
{
  return OUTPUT_SEPARATE(encoded, out) ? value(encoded, TC_ASN1_SEQUENCE, out) : TC_TLV_ARGUMENT;
}
#endif
#if TC_DER_OPERATIONS & TC_DER_OP_SET
TC_TLV_result TC_DER_set(TC_bytes encoded, TC_bytes* out)
{
  return OUTPUT_SEPARATE(encoded, out) ? value(encoded, TC_ASN1_SET, out) : TC_TLV_ARGUMENT;
}
#endif

#if NEED_FIELDS
static TC_TLV_result sequence_fields(TC_bytes encoded, TC_bytes* fields, size_t minimum,
                                     size_t maximum)
{
  const TC_TLV_limits limits = {SIZE_MAX, SIZE_MAX, maximum + 1, 1};
  TC_bytes contents;
  TC_TLV_reader reader;
  TC_TLV_element element;
  TC_TLV_result result = tc_der_sequence(encoded, &contents);
  if (result != TC_TLV_OK)
    return result;
  result = tc_tlv_reader_init(&reader, contents, TC_TLV_DER, &limits);
  if (result != TC_TLV_OK)
    return result;
  for (size_t i = 0; i < maximum; ++i) {
    result = tc_tlv_next(&reader, &element);
    if (result == TC_TLV_END && i >= minimum) {
      for (; i < maximum; ++i)
        fields[i] = (TC_bytes){NULL, 0};
      return TC_TLV_OK;
    }
    /* The enclosing SEQUENCE is complete, so MORE is a malformed child. */
    if (result != TC_TLV_OK)
      return TC_TLV_INVALID;
    fields[i] = element.encoded;
  }
  return tc_tlv_next(&reader, &element) == TC_TLV_END ? TC_TLV_OK : TC_TLV_INVALID;
}
#endif

#if NEED_PAIR
static TC_TLV_result pair(TC_bytes encoded, TC_bytes fields[2], int optional_second)
{
  return sequence_fields(encoded, fields, optional_second ? 1 : 2, 2);
}
#endif

#if NEED_ALGORITHM
TC_TLV_result tc_der_algorithm_identifier(TC_bytes encoded, TC_DER_algorithm* out)
{
  TC_bytes fields[2];
  TC_DER_algorithm algorithm;
  TC_TLV_result result;
  if (!OUTPUT_SEPARATE(encoded, out))
    return TC_TLV_ARGUMENT;
  result = pair(encoded, fields, 1);
  if (result != TC_TLV_OK)
    return result;
  result = tc_der_oid(fields[0], &algorithm.oid);
  if (result != TC_TLV_OK)
    return result;
  algorithm.parameters = fields[1];
  *out = algorithm;
  return TC_TLV_OK;
}
#endif

#if NEED_POSITIVE
TC_TLV_result tc_der_positive_integer(TC_bytes encoded, TC_bytes* out)
{
  TC_bytes integer;
  int negative;
  if (!OUTPUT_SEPARATE(encoded, out))
    return TC_TLV_ARGUMENT;
  TC_TLV_result result = tc_der_integer(encoded, &integer, &negative);
  if (result != TC_TLV_OK)
    return result;
  if (negative || (integer.length == 1 && integer.data[0] == 0))
    return TC_TLV_INVALID;
  if (integer.data[0] == 0) {
    ++integer.data;
    --integer.length;
  }
  *out = integer;
  return TC_TLV_OK;
}
#endif

#if NEED_POSITIVE_PAIR
static TC_TLV_result positive_integer_pair(TC_bytes encoded, TC_bytes* first, TC_bytes* second)
{
  TC_bytes fields[2];
  TC_TLV_result result = pair(encoded, fields, 0);
  if (result != TC_TLV_OK)
    return result;
  result = tc_der_positive_integer(fields[0], first);
  if (result != TC_TLV_OK)
    return result;
  return tc_der_positive_integer(fields[1], second);
}
#endif

#if NEED_RSA_PUBLIC
TC_TLV_result tc_der_rsa_public(TC_bytes encoded, TC_DER_rsa_public_key* out)
{
  TC_DER_rsa_public_key key;
  if (!OUTPUT_SEPARATE(encoded, out))
    return TC_TLV_ARGUMENT;
  const TC_TLV_result result = positive_integer_pair(encoded, &key.modulus, &key.exponent);
  if (result != TC_TLV_OK)
    return result;
  *out = key;
  return TC_TLV_OK;
}
#endif

/* RFC 8017 appendix A.1.2 RSAPrivateKey. Version 1 (multi-prime, with an
 * optional otherPrimeInfos tenth field) is UNSUPPORTED. */
#if NEED_RSA_PRIVATE
TC_TLV_result tc_der_rsa_private(TC_bytes encoded, TC_DER_rsa_private_key* out)
{
  enum { TWO_PRIME = 0, MULTI_PRIME = 1 };
  TC_bytes fields[10];
  TC_DER_rsa_private_key key;
  uint32_t version;
  if (!OUTPUT_SEPARATE(encoded, out))
    return TC_TLV_ARGUMENT;
  TC_TLV_result result = sequence_fields(encoded, fields, 9, 10);
  if (result != TC_TLV_OK)
    return result;
  result = tc_der_uint32(fields[0], &version);
  /* A version above UINT32_MAX is neither defined version. */
  if (result == TC_TLV_LIMIT)
    return TC_TLV_INVALID;
  if (result != TC_TLV_OK)
    return result;
  if (version == MULTI_PRIME)
    return TC_TLV_UNSUPPORTED;
  if (version != TWO_PRIME || fields[9].data)
    return TC_TLV_INVALID;
  TC_bytes* components[] = {&key.modulus,   &key.public_exponent, &key.private_exponent,
                            &key.prime1,    &key.prime2,          &key.exponent1,
                            &key.exponent2, &key.coefficient};
  for (size_t i = 0; i < sizeof components / sizeof *components; ++i) {
    result = tc_der_positive_integer(fields[i + 1], components[i]);
    if (result != TC_TLV_OK)
      return result;
  }
  *out = key;
  return TC_TLV_OK;
}
#endif

#if NEED_PUBLIC_INFO
TC_TLV_result tc_der_subject_public_key(TC_bytes encoded, TC_DER_public_key* out)
{
  TC_bytes fields[2];
  TC_DER_public_key key;
  TC_TLV_result result;
  unsigned unused;
  if (!OUTPUT_SEPARATE(encoded, out))
    return TC_TLV_ARGUMENT;
  result = pair(encoded, fields, 0);
  if (result != TC_TLV_OK)
    return result;
  result = tc_der_algorithm_identifier(fields[0], &key.algorithm);
  if (result != TC_TLV_OK)
    return result;
  result = tc_der_bit_string(fields[1], &key.key, &unused);
  if (result != TC_TLV_OK)
    return result;
  if (unused || !key.key.length)
    return TC_TLV_INVALID;
  *out = key;
  return TC_TLV_OK;
}
#endif

#if NEED_PRIVATE_INFO
TC_TLV_result tc_der_private_key_info(TC_bytes encoded, TC_DER_private_key* out)
{
  enum {
    VERSION = 0,
    ALGORITHM = 1,
    KEY = 2,
    OPTIONAL = 3,
    FIELD_COUNT = 5,
    OCTET_STRING = 0x04,
    IMPLICIT_ATTRIBUTES = 0xa0,
    IMPLICIT_PUBLIC_KEY = 0x81,
    PRIVATE_ONLY = 0,
    WITH_PUBLIC_KEY = 1
  };
  TC_bytes fields[FIELD_COUNT];
  TC_DER_private_key key;
  uint32_t version;
  if (!OUTPUT_SEPARATE(encoded, out))
    return TC_TLV_ARGUMENT;
  TC_TLV_result result = sequence_fields(encoded, fields, 3, FIELD_COUNT);
  if (result != TC_TLV_OK)
    return result;
  result = tc_der_uint32(fields[VERSION], &version);
  /* RFC 5958 section 2: a later version, however large, is a newer syntax. */
  if (result == TC_TLV_LIMIT)
    return TC_TLV_UNSUPPORTED;
  if (result != TC_TLV_OK)
    return result;
  if (version > WITH_PUBLIC_KEY)
    return TC_TLV_UNSUPPORTED;
  result = tc_der_algorithm_identifier(fields[ALGORITHM], &key.algorithm);
  if (result != TC_TLV_OK)
    return result;
  result = value(fields[KEY], OCTET_STRING, &key.key);
  if (result != TC_TLV_OK)
    return result;
  key.attributes = (TC_bytes){NULL, 0};
  key.public_key = (TC_bytes){NULL, 0};
  key.public_key_unused = 0;
  size_t next = OPTIONAL;
  if (fields[next].data && fields[next].data[0] == IMPLICIT_ATTRIBUTES) {
    result = value(fields[next], IMPLICIT_ATTRIBUTES, &key.attributes);
    if (result != TC_TLV_OK)
      return result;
    ++next;
  }
  if (fields[next].data) {
    TC_bytes bits;
    if (version != WITH_PUBLIC_KEY)
      return TC_TLV_INVALID;
    result = value(fields[next], IMPLICIT_PUBLIC_KEY, &bits);
    if (result != TC_TLV_OK)
      return result;
    result = tc_der_bit_string_contents(bits, &key.public_key, &key.public_key_unused);
    if (result != TC_TLV_OK)
      return result;
    ++next;
  } else if (version != PRIVATE_ONLY) {
    return TC_TLV_INVALID;
  }
  if (next < FIELD_COUNT && fields[next].data)
    return TC_TLV_INVALID;
  *out = key;
  return TC_TLV_OK;
}
#endif

#if NEED_SIGNATURE
TC_TLV_result tc_der_ecdsa_signature(TC_bytes encoded, TC_DER_signature_pair* out)
{
  TC_DER_signature_pair signature;
  if (!OUTPUT_SEPARATE(encoded, out))
    return TC_TLV_ARGUMENT;
  const TC_TLV_result result = positive_integer_pair(encoded, &signature.r, &signature.s);
  if (result != TC_TLV_OK)
    return result;
  *out = signature;
  return TC_TLV_OK;
}
#endif

#if TC_DER_OPERATIONS & TC_DER_OP_INTEGER
TC_TLV_result TC_DER_integer(TC_bytes encoded, TC_bytes* twos_complement, int* negative)
{
  return tc_der_integer(encoded, twos_complement, negative);
}
#endif

#if TC_DER_OPERATIONS & TC_DER_OP_POSITIVE_INTEGER
TC_TLV_result TC_DER_positive_integer(TC_bytes encoded, TC_bytes* magnitude)
{
  return tc_der_positive_integer(encoded, magnitude);
}
#endif

#if TC_DER_OPERATIONS & TC_DER_OP_INTEGER_CONTENTS
TC_TLV_result TC_DER_integer_contents(TC_bytes contents)
{
  return tc_der_integer_contents(contents);
}
#endif

#if TC_DER_OPERATIONS & TC_DER_OP_UINT32
TC_TLV_result TC_DER_uint32(TC_bytes encoded, uint32_t* out)
{
  return tc_der_uint32(encoded, out);
}
#endif

#if TC_DER_OPERATIONS & TC_DER_OP_UINT32_CONTENTS
TC_TLV_result TC_DER_uint32_contents(TC_bytes contents, uint32_t* out)
{
  return tc_der_uint32_contents(contents, out);
}
#endif

#if TC_DER_OPERATIONS & TC_DER_OP_BIT_STRING
TC_TLV_result TC_DER_bit_string(TC_bytes encoded, TC_bytes* bits, unsigned* unused)
{
  return tc_der_bit_string(encoded, bits, unused);
}
#endif

#if TC_DER_OPERATIONS & TC_DER_OP_OID
TC_TLV_result TC_DER_oid(TC_bytes encoded, TC_bytes* oid)
{
  return tc_der_oid(encoded, oid);
}
#endif

#if TC_DER_OPERATIONS & TC_DER_OP_OID_CONTENTS
TC_TLV_result TC_DER_oid_contents(TC_bytes contents)
{
  return tc_der_oid_contents(contents);
}
#endif

#if TC_DER_OPERATIONS & TC_DER_OP_BOOLEAN
TC_TLV_result TC_DER_boolean(TC_bytes encoded, int* out)
{
  return tc_der_boolean(encoded, out);
}
#endif

#if TC_DER_OPERATIONS & TC_DER_OP_NULL
TC_TLV_result TC_DER_null(TC_bytes encoded)
{
  return tc_der_null(encoded);
}
#endif

#if TC_DER_OPERATIONS & TC_DER_OP_SEQUENCE
TC_TLV_result TC_DER_sequence(TC_bytes encoded, TC_bytes* contents)
{
  return tc_der_sequence(encoded, contents);
}
#endif

#if TC_DER_OPERATIONS & TC_DER_OP_ALGORITHM_IDENTIFIER
TC_TLV_result TC_DER_algorithm_identifier(TC_bytes encoded, TC_DER_algorithm* out)
{
  return tc_der_algorithm_identifier(encoded, out);
}
#endif

#if TC_DER_OPERATIONS & TC_DER_OP_SUBJECT_PUBLIC_KEY
TC_TLV_result TC_DER_subject_public_key(TC_bytes encoded, TC_DER_public_key* out)
{
  return tc_der_subject_public_key(encoded, out);
}
#endif

#if TC_DER_OPERATIONS & TC_DER_OP_PRIVATE_KEY_INFO
TC_TLV_result TC_DER_private_key_info(TC_bytes encoded, TC_DER_private_key* out)
{
  return tc_der_private_key_info(encoded, out);
}
#endif

#if TC_DER_OPERATIONS & TC_DER_OP_RSA_PUBLIC
TC_TLV_result TC_DER_rsa_public(TC_bytes encoded, TC_DER_rsa_public_key* out)
{
  return tc_der_rsa_public(encoded, out);
}
#endif

#if TC_DER_OPERATIONS & TC_DER_OP_RSA_PRIVATE
TC_TLV_result TC_DER_rsa_private(TC_bytes encoded, TC_DER_rsa_private_key* out)
{
  return tc_der_rsa_private(encoded, out);
}
#endif

#if TC_DER_OPERATIONS & TC_DER_OP_ECDSA_SIGNATURE
TC_TLV_result TC_DER_ecdsa_signature(TC_bytes encoded, TC_DER_signature_pair* out)
{
  return tc_der_ecdsa_signature(encoded, out);
}
#endif
#endif
