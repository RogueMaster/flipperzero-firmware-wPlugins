/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */

#ifndef TC_SCP11_CERTIFICATES_IMPL_H
#define TC_SCP11_CERTIFICATES_IMPL_H

#ifndef TC_SCP11_IMPLEMENTATION
#error "Only scp11.c may include this implementation"
#endif

TC_SCP_result TC_SCP11_certificate_store_parse(TC_bytes encoded, size_t max_certificates,
                                               TC_SCP11_certificate_store* out)
{
  TC_TLV_element outer;
  TC_SCP11_certificate_store parsed = {0};
  if (out == NULL || !scp11_span_valid(encoded) ||
      !scp11_disjoint(encoded, (TC_bytes){(const uint8_t*)out, sizeof *out}))
    return TC_SCP_ARGUMENT;
  if (!scp11_take_tlv(&encoded, &outer) || encoded.length != 0 || !tc_tlv_tag_is(&outer, 0xbf21) ||
      outer.value.length == 0)
    return TC_SCP_INVALID;

  TC_bytes certificates = outer.value;
  while (certificates.length != 0) {
    TC_TLV_element certificate;
    TC_SCP11_certificate_format format;
    if (parsed.count == max_certificates)
      return TC_SCP_LIMIT;
    if (!scp11_take_tlv(&certificates, &certificate) || certificate.value.length == 0)
      return TC_SCP_INVALID;
    if (tc_tlv_tag_is(&certificate, 0x7f21))
      format = TC_SCP11_CERTIFICATE_GP;
    else if (tc_tlv_tag_is(&certificate, TC_ASN1_SEQUENCE))
      format = TC_SCP11_CERTIFICATE_X509;
    else
      return TC_SCP_INVALID;
    if (parsed.count != 0 && parsed.format != format)
      return TC_SCP_INVALID;
    parsed.format = format;
    parsed.leaf = certificate.encoded;
    ++parsed.count;
  }
  parsed.intermediates = (TC_bytes){outer.value.data, outer.value.length - parsed.leaf.length};
  *out = parsed;
  return TC_SCP_OK;
}

TC_SCP_result TC_SCP11_certificate_store_chain(TC_bytes encoded, TC_bytes* chain, size_t capacity,
                                               size_t* count)
{
  TC_SCP11_certificate_store store;
  if (count == NULL || capacity > SIZE_MAX / sizeof *chain || !scp11_span_valid(encoded) ||
      !tc_internal_span_valid(chain, capacity * sizeof *chain))
    return TC_SCP_ARGUMENT;
  const TC_bytes entries = {(const uint8_t*)chain, capacity * sizeof *chain};
  const TC_bytes length = {(const uint8_t*)count, sizeof *count};
  if (!scp11_disjoint(encoded, entries) || !scp11_disjoint(encoded, length) ||
      !scp11_disjoint(entries, length))
    return TC_SCP_ARGUMENT;
  const TC_SCP_result result = TC_SCP11_certificate_store_parse(encoded, capacity, &store);
  if (result != TC_SCP_OK)
    return result;
  TC_bytes remaining = store.intermediates;
  for (size_t i = 0; i + 1 < store.count; ++i) {
    TC_TLV_element certificate;
    if (!scp11_take_tlv(&remaining, &certificate))
      return TC_SCP_ERROR;
    chain[i] = certificate.encoded;
  }
  chain[store.count - 1] = store.leaf;
  *count = store.count;
  return TC_SCP_OK;
}

static int scp11_take_optional(TC_bytes* input, uint32_t tag, TC_bytes* value)
{
  TC_bytes remaining = *input;
  if (!scp11_take_field(&remaining, tag, value))
    return 0;
  *input = remaining;
  return 1;
}

static int scp11_bcd_date(TC_bytes value)
{
  if (value.length != 4)
    return 0;
  for (size_t i = 0; i < value.length; ++i)
    if ((value.data[i] >> 4) > 9 || (value.data[i] & 0x0fu) > 9)
      return 0;
  return 1;
}

TC_SCP_result TC_SCP11_gp_certificate_parse(TC_bytes encoded, TC_SCP11_gp_certificate* out)
{
  TC_SCP11_gp_certificate parsed = {0};
  TC_bytes fields, usage, discretionary, key;
  if (out == NULL || !scp11_span_valid(encoded) ||
      !scp11_disjoint(encoded, (TC_bytes){(const uint8_t*)out, sizeof *out}))
    return TC_SCP_ARGUMENT;
  if (!scp11_take_field(&encoded, 0x7f21, &fields) || encoded.length != 0)
    return TC_SCP_INVALID;

  const TC_bytes body = fields;
  if (!scp11_take_field(&fields, 0x93, &parsed.serial) || parsed.serial.length == 0 ||
      parsed.serial.length > 16 || !scp11_take_field(&fields, 0x42, &parsed.issuer) ||
      parsed.issuer.length == 0 || parsed.issuer.length > 16 ||
      !scp11_take_field(&fields, 0x5f20, &parsed.subject) || parsed.subject.length == 0 ||
      !scp11_take_field(&fields, 0x95, &usage))
    return TC_SCP_INVALID;
  if (usage.length == 2 && usage.data[0] == 0 && usage.data[1] == 0x80)
    parsed.usage = TC_SCP11_GP_KEY_AGREEMENT;
  else if (usage.length == 1 && usage.data[0] == 0x82)
    parsed.usage = TC_SCP11_GP_SIGNATURE_VERIFICATION;
  else
    return TC_SCP_INVALID;
  if (scp11_take_optional(&fields, 0x5f25, &parsed.effective_date) &&
      !scp11_bcd_date(parsed.effective_date))
    return TC_SCP_INVALID;
  if (!scp11_take_field(&fields, 0x5f24, &parsed.expiration_date) ||
      !scp11_bcd_date(parsed.expiration_date))
    return TC_SCP_INVALID;
  if ((scp11_take_optional(&fields, 0x53, &discretionary) ||
       scp11_take_optional(&fields, 0x73, &discretionary)) &&
      (discretionary.length == 0 || discretionary.length > 127))
    return TC_SCP_INVALID;
  if (scp11_take_optional(&fields, 0xbf20, &parsed.authorizations) &&
      parsed.usage != TC_SCP11_GP_KEY_AGREEMENT)
    return TC_SCP_INVALID;
  if (!scp11_take_field(&fields, 0x7f49, &key) || !scp11_take_field(&key, 0xb0, &parsed.point) ||
      parsed.point.length < 3 || parsed.point.length > 133 || !(parsed.point.length & 1u) ||
      parsed.point.data[0] != 0x04 ||
      !scp11_take_field(&key, 0xf0, &parsed.key_parameter_reference) ||
      parsed.key_parameter_reference.length < 1 || parsed.key_parameter_reference.length > 2 ||
      key.length != 0)
    return TC_SCP_INVALID;

  parsed.signed_data = (TC_bytes){body.data, body.length - fields.length};
  if (!scp11_take_field(&fields, 0x5f37, &parsed.signature) || parsed.signature.length == 0 ||
      fields.length != 0)
    return TC_SCP_INVALID;
  *out = parsed;
  return TC_SCP_OK;
}

#if TC_EC_VERIFY_MASK
static TC_SCP_result scp11_gp_verify(const TC_SCP11_gp_certificate* certificate,
                                     TC_EC_curve issuer_curve, TC_hash_algorithm hash,
                                     TC_bytes issuer_point, size_t width,
                                     TC_ECDSA_workspace* workspace, TC_work_budget* work)
{
  uint8_t digest[64];
  size_t digest_length;
  TC_status status;
  if (certificate->signature.length != 2 * width)
    return TC_SCP_INVALID;

  switch (hash) {
#if TC_SHA256_PUBLIC_ONESHOT
  case TC_HASH_SHA256:
    digest_length = TC_SHA256_DIGESTLEN;
    status = TC_SHA256_digest(certificate->signed_data, digest);
    break;
#endif
#if TC_SHA384_PUBLIC_ONESHOT
  case TC_HASH_SHA384:
    digest_length = TC_SHA384_DIGESTLEN;
    status = TC_SHA384_digest(certificate->signed_data, digest);
    break;
#endif
#if TC_SHA512_PUBLIC_ONESHOT
  case TC_HASH_SHA512:
    digest_length = TC_SHA512_DIGESTLEN;
    status = TC_SHA512_digest(certificate->signed_data, digest);
    break;
#endif
  default:
    return TC_SCP_UNSUPPORTED;
  }
  if (status != TC_OK)
    return TC_SCP_ERROR;
  return TC_ECDSA_verify_digest(issuer_curve, issuer_point, (TC_bytes){digest, digest_length},
                                certificate->signature, workspace, work);
}
TC_SCP_result TC_SCP11_gp_certificate_verify_signature(TC_bytes encoded, TC_EC_curve issuer_curve,
                                                       TC_hash_algorithm hash,
                                                       TC_bytes issuer_point,
                                                       TC_ECDSA_workspace* workspace,
                                                       TC_work_budget* work)
{
  TC_SCP11_gp_certificate certificate;
  const size_t width = TC_EC_coordinate_bytes(issuer_curve);
  const TC_bytes scratch = {(const uint8_t*)workspace, sizeof *workspace};
  const TC_bytes budget = {(const uint8_t*)work, sizeof *work};
  if (workspace == NULL || work == NULL || !scp11_span_valid(issuer_point) ||
      !scp11_disjoint(encoded, scratch) || !scp11_disjoint(encoded, budget))
    return TC_SCP_ARGUMENT;
  if (width == 0)
    return TC_SCP_UNSUPPORTED;
  const TC_SCP_result parsed = TC_SCP11_gp_certificate_parse(encoded, &certificate);
  if (parsed != TC_SCP_OK)
    return parsed;
  return scp11_gp_verify(&certificate, issuer_curve, hash, issuer_point, width, workspace, work);
}

#endif

#if TC_EC_VERIFY_MASK && TC_EC_VALIDATE_MASK
static TC_SCP_result scp11_gp_curve(TC_bytes reference, TC_EC_curve* curve)
{
  if (reference.length != 1)
    return TC_SCP_UNSUPPORTED;
  /* GlobalPlatform Amendment E, Table 4-3. */
  switch (reference.data[0]) {
  case 0x00:
    *curve = TC_EC_P256;
    break;
  case 0x01:
    *curve = TC_EC_P384;
    break;
  case 0x02:
    *curve = TC_EC_P521;
    break;
  case 0x03:
    *curve = TC_EC_BRAINPOOL_P256;
    break;
  case 0x05:
    *curve = TC_EC_BRAINPOOL_P384;
    break;
  case 0x07:
    *curve = TC_EC_BRAINPOOL_P512;
    break;
  default:
    return TC_SCP_UNSUPPORTED;
  }
  return TC_SCP_OK;
}

static uint32_t scp11_date_number(TC_bytes bcd)
{
  uint32_t value = 0;
  for (size_t i = 0; i < bcd.length; ++i)
    value = value * 100u + (bcd.data[i] >> 4) * 10u + (bcd.data[i] & 0x0fu);
  return value;
}

static int scp11_valid_date(uint32_t date)
{
  const uint32_t year = date / 10000u;
  return year <= 9999u && tc_internal_calendar_date((unsigned)year, (unsigned)(date / 100u % 100u),
                                                    (unsigned)(date % 100u));
}

static int scp11_identifier_matches(TC_bytes left, TC_bytes right)
{
  return left.length != 0 && tc_pki_equal(left, right);
}

TC_SCP_result TC_SCP11_gp_store_authorize(TC_bytes encoded, size_t max_certificates,
                                          const TC_SCP11_gp_anchor* anchor,
                                          TC_bytes expected_subject, uint32_t today,
                                          TC_ECDSA_workspace* workspace, TC_work_budget* work,
                                          TC_SCP11_gp_certificate* out)
{
  TC_SCP11_certificate_store store;
  TC_SCP11_gp_certificate leaf = {0};
  if (anchor == NULL || out == NULL || workspace == NULL || work == NULL ||
      !scp11_span_valid(encoded) || !scp11_span_valid(expected_subject) ||
      expected_subject.length == 0 || !scp11_valid_date(today) ||
      !scp11_span_valid(anchor->identifier) || anchor->identifier.length == 0 ||
      !scp11_span_valid(anchor->point))
    return TC_SCP_ARGUMENT;
  const TC_bytes writable[] = {{(const uint8_t*)workspace, sizeof *workspace},
                               {(const uint8_t*)work, sizeof *work},
                               {(const uint8_t*)out, sizeof *out}};
  const TC_bytes inputs[] = {encoded,
                             expected_subject,
                             anchor->identifier,
                             anchor->point,
                             {(const uint8_t*)anchor, sizeof *anchor}};
  if (!tc_internal_writes_disjoint(writable, sizeof writable / sizeof writable[0], inputs,
                                   sizeof inputs / sizeof inputs[0]))
    return TC_SCP_ARGUMENT;
  TC_SCP_result result = TC_SCP11_certificate_store_parse(encoded, max_certificates, &store);
  if (result != TC_SCP_OK)
    return result;
  if (store.format != TC_SCP11_CERTIFICATE_GP)
    return TC_SCP_UNSUPPORTED;

  TC_SCP11_gp_anchor issuer = *anchor;
  TC_bytes certificates = store.intermediates;
  for (size_t i = 0; i < store.count; ++i) {
    const int last = i + 1 == store.count;
    TC_bytes certificate = store.leaf;
    if (!last) {
      TC_TLV_element element;
      if (!scp11_take_tlv(&certificates, &element))
        return TC_SCP_INVALID;
      certificate = element.encoded;
    }
    result = TC_SCP11_gp_certificate_parse(certificate, &leaf);
    if (result != TC_SCP_OK)
      return result;
    const uint32_t expiration = scp11_date_number(leaf.expiration_date);
    const uint32_t effective = scp11_date_number(leaf.effective_date);
    const TC_SCP11_gp_usage usage =
        last ? TC_SCP11_GP_KEY_AGREEMENT : TC_SCP11_GP_SIGNATURE_VERIFICATION;
    if (!scp11_identifier_matches(leaf.issuer, issuer.identifier) || leaf.usage != usage ||
        !scp11_valid_date(expiration) || today > expiration ||
        (leaf.effective_date.length != 0 && (!scp11_valid_date(effective) || today < effective)) ||
        (last && !scp11_identifier_matches(leaf.subject, expected_subject)))
      return TC_SCP_INVALID;

    TC_EC_curve subject_curve;
    result = scp11_gp_curve(leaf.key_parameter_reference, &subject_curve);
    if (result != TC_SCP_OK)
      return result;
    TC_hash_algorithm hash;
    const size_t issuer_width = TC_EC_coordinate_bytes(issuer.curve);
    switch (issuer_width) {
    case 32:
      hash = TC_HASH_SHA256;
      break;
    case 48:
      hash = TC_HASH_SHA384;
      break;
    case 64:
    case 66:
      hash = TC_HASH_SHA512;
      break;
    default:
      return TC_SCP_UNSUPPORTED;
    }
    result =
        scp11_gp_verify(&leaf, issuer.curve, hash, issuer.point, issuer_width, workspace, work);
    if (result != TC_SCP_OK)
      return result;
    issuer = (TC_SCP11_gp_anchor){leaf.subject, leaf.point, subject_curve};
  }
  if (tc_ec_scp11_coordinate_bytes(issuer.curve) == 0)
    return TC_SCP_UNSUPPORTED;
  result = TC_EC_validate_public_key(issuer.curve, leaf.point, &workspace->ec, work);
  if (result != TC_SCP_OK)
    return result;
  *out = leaf;
  return TC_SCP_OK;
}
#endif

#endif
