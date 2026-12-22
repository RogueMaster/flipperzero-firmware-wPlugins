/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include <tiny_crypto/common.h>
#include "der_internal.h"
#include "tlv_internal.h"
#if TC_X509_NEEDS_CERTIFICATE || (TC_ENABLE_X509_PUBLIC_KEY && TC_X509_PUBLIC_KEY_TYPES)
#include "x509_key_internal.h"
#include "internal.h"
#include "pki_internal.h"
#include "pki_key_internal.h"
#include "rsa_key_internal.h"
#include <limits.h>
#include <string.h>

#if TC_X509_KEY_NEEDED(DSA)
static TC_TLV_result integer(TC_TLV_reader* reader, TC_bytes* out)
{
  TC_TLV_element element;
  if (tc_tlv_next(reader, &element) != TC_TLV_OK)
    return TC_TLV_INVALID;
  return tc_der_positive_integer(element.encoded, out) == TC_TLV_OK ? TC_TLV_OK : TC_TLV_INVALID;
}

#endif

#if TC_X509_KEY_NEEDED(RSA) || TC_X509_KEY_NEEDED(RSA_PSS) || TC_X509_KEY_NEEDED(DSA)
static TC_TLV_result bit_count(TC_bytes value, unsigned* bits)
{
  uint8_t first = value.data[0];
  unsigned count = 0;
  if (value.length > UINT_MAX / 8)
    return TC_TLV_LIMIT;
  while (first) {
    ++count;
    first >>= 1;
  }
  *bits = (unsigned)(value.length - 1) * 8 + count;
  return TC_TLV_OK;
}

#endif

#if TC_X509_KEY_NEEDED(RSA) || TC_X509_KEY_NEEDED(RSA_PSS)
static TC_TLV_result rsa(TC_X509_public_key* key)
{
  TC_DER_rsa_public_key parsed;
  if (tc_der_rsa_public(key->key, &parsed) != TC_TLV_OK)
    return TC_TLV_INVALID;
  key->modulus = parsed.modulus;
  key->exponent = parsed.exponent;
  if (!tc_rsa_public_shape_valid(key->modulus, key->exponent))
    return TC_TLV_INVALID;
  return bit_count(key->modulus, &key->bits);
}

#endif

#if TC_X509_KEY_NEEDED(DSA)
/* RFC 3279 section 2.3.2: DSAPublicKey ::= INTEGER, and the optional
 * Dss-Parms ::= SEQUENCE { p, q, g } sets the key size from p. */
static TC_TLV_result dsa(TC_X509_public_key* key)
{
  enum { DSS_PARMS_ELEMENTS = 4, DSS_PARMS_DEPTH = 1 };
  TC_bytes parameters = key->algorithm.parameters, value;
  TC_TLV_reader reader;
  TC_TLV_result result;
  if (tc_der_positive_integer(key->key, &value) != TC_TLV_OK)
    return TC_TLV_INVALID;
  if (!parameters.length)
    return TC_TLV_OK;
  /* The fixed schema bounds the parameter parse. */
  const TC_TLV_limits schema = {parameters.length, parameters.length, DSS_PARMS_ELEMENTS,
                                DSS_PARMS_DEPTH};
  if (tc_pki_value_open(&reader, parameters, TC_ASN1_SEQUENCE, &schema, 0) != TC_TLV_OK ||
      integer(&reader, &value) != TC_TLV_OK)
    return TC_TLV_INVALID;
  result = bit_count(value, &key->bits);
  if (result != TC_TLV_OK)
    return result;
  if (integer(&reader, &value) != TC_TLV_OK || integer(&reader, &value) != TC_TLV_OK ||
      !tc_pki_end(&reader))
    return TC_TLV_INVALID;
  return TC_TLV_OK;
}

#endif

#if TC_X509_KEY_NEEDED(EC)
static TC_TLV_result ec(TC_X509_public_key* key)
{
  size_t coordinate;
  uint8_t form = key->key.data[0];
  if (tc_der_oid(key->algorithm.parameters, &key->curve_oid) != TC_TLV_OK)
    return TC_TLV_INVALID;
  key->curve = tc_pki_curve(key->curve_oid, &key->bits);
  if (form != 2 && form != 3 && form != 4)
    return TC_TLV_INVALID;
  if (key->bits) {
    coordinate = (key->bits + 7u) / 8u;
    if (key->key.length != 1 + coordinate * (form == 4 ? 2u : 1u))
      return TC_TLV_INVALID;
  } else if (key->key.length < 2 || (form == 4 && !(key->key.length & 1)))
    return TC_TLV_INVALID;
  return TC_TLV_OK;
}

#endif

static unsigned key_type(TC_bytes oid, TC_key_type* type)
{
  if (tc_pki_equal(oid, tc_pki_rsa_encryption_oid())) {
    *type = TC_KEY_RSA;
    return TC_X509_KEY_TYPE_RSA;
  }
  if (tc_pki_equal(oid, tc_pki_rsa_pss_oid())) {
    *type = TC_KEY_RSA_PSS;
    return TC_X509_KEY_TYPE_RSA_PSS;
  }
  if (tc_pki_equal(oid, tc_pki_ec_public_key_oid())) {
    *type = TC_KEY_EC;
    return TC_X509_KEY_TYPE_EC;
  }
  if (tc_pki_equal(oid, tc_pki_dsa_oid())) {
    *type = TC_KEY_DSA;
    return TC_X509_KEY_TYPE_DSA;
  }
  if (oid.length == 3 && oid.data[0] == 0x2b && oid.data[1] == 0x65) {
    switch (oid.data[2]) {
    case 110:
      *type = TC_KEY_X25519;
      return TC_X509_KEY_TYPE_X25519;
    case 111:
      *type = TC_KEY_X448;
      return TC_X509_KEY_TYPE_X448;
    case 112:
      *type = TC_KEY_ED25519;
      return TC_X509_KEY_TYPE_ED25519;
    case 113:
      *type = TC_KEY_ED448;
      return TC_X509_KEY_TYPE_ED448;
    }
  }
  *type = TC_KEY_UNKNOWN;
  return TC_X509_KEY_TYPE_UNKNOWN;
}

static TC_TLV_result check_key(unsigned format, TC_X509_public_key* key)
{
  switch (format) {
#if TC_X509_KEY_NEEDED(RSA)
  case TC_X509_KEY_TYPE_RSA:
    if (tc_der_null(key->algorithm.parameters) != TC_TLV_OK)
      return TC_TLV_INVALID;
    return rsa(key);
#endif
#if TC_X509_KEY_NEEDED(RSA_PSS)
  case TC_X509_KEY_TYPE_RSA_PSS:
    if (key->algorithm.parameters.length) {
      TC_TLV_result result = tc_x509_pss_parameters(key->algorithm.parameters);
      if (result != TC_TLV_OK)
        return result;
    }
    return rsa(key);
#endif
#if TC_X509_KEY_NEEDED(EC)
  case TC_X509_KEY_TYPE_EC:
    return ec(key);
#endif
#if TC_X509_KEY_NEEDED(DSA)
  case TC_X509_KEY_TYPE_DSA:
    return dsa(key);
#endif
#if TC_X509_KEY_NEEDED(UNKNOWN)
  case TC_X509_KEY_TYPE_UNKNOWN:
    return TC_TLV_OK;
#endif
#if TC_X509_KEY_NEEDED(ED25519)
  case TC_X509_KEY_TYPE_ED25519:
#endif
#if TC_X509_KEY_NEEDED(X25519)
  case TC_X509_KEY_TYPE_X25519:
#endif
#if TC_X509_KEY_NEEDED(ED448)
  case TC_X509_KEY_TYPE_ED448:
#endif
#if TC_X509_KEY_NEEDED(X448)
  case TC_X509_KEY_TYPE_X448:
#endif
#if TC_X509_KEY_NEEDED(ED25519) || TC_X509_KEY_NEEDED(X25519) || TC_X509_KEY_NEEDED(ED448) ||      \
    TC_X509_KEY_NEEDED(X448)
  {
    const int narrow = format == TC_X509_KEY_TYPE_ED25519 || format == TC_X509_KEY_TYPE_X25519;
    const size_t bytes = narrow ? 32 : format == TC_X509_KEY_TYPE_X448 ? 56 : 57;
    if (key->algorithm.parameters.length || key->key.length != bytes)
      return TC_TLV_INVALID;
    key->bits = narrow ? 255 : 448;
    return TC_TLV_OK;
  }
#endif
  default:
    (void)key;
    return TC_TLV_UNSUPPORTED;
  }
}

static TC_TLV_result read_key(TC_bytes encoded, unsigned types, TC_X509_public_key* out)
{
  TC_DER_public_key decoded;
  TC_X509_public_key key;
  TC_TLV_result result;
  if (!out || !tc_internal_ranges_disjoint(out, sizeof *out, encoded.data, encoded.length))
    return TC_TLV_ARGUMENT;
  result = tc_der_subject_public_key(encoded, &decoded);
  if (result != TC_TLV_OK)
    return result;
  memset(&key, 0, sizeof key);
  key.algorithm = decoded.algorithm;
  key.key = decoded.key;
  const unsigned format = key_type(key.algorithm.oid, &key.type);
  if (!(types & format))
    return TC_TLV_UNSUPPORTED;
  result = check_key(format, &key);
  if (result == TC_TLV_OK)
    *out = key;
  return result;
}

#if TC_X509_NEEDS_CERTIFICATE
TC_TLV_result tc_x509_subject_public_key(TC_bytes encoded, TC_X509_public_key* out)
{
  return read_key(encoded, TC_X509_KEY_TYPE_ALL, out);
}
#endif

#if TC_ENABLE_X509_PUBLIC_KEY && TC_X509_PUBLIC_KEY_TYPES
TC_TLV_result TC_X509_subject_public_key(TC_bytes encoded, TC_X509_public_key* out)
{
  const TC_TLV_result result = read_key(encoded, TC_X509_PUBLIC_KEY_TYPES, out);
  return result == TC_TLV_MORE ? TC_TLV_INVALID : result;
}
#endif
#endif
