/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */

#ifndef TC_SCP11_AUTHORIZATIONS_IMPL_H
#define TC_SCP11_AUTHORIZATIONS_IMPL_H

#ifndef TC_SCP11_IMPLEMENTATION
#error "Only scp11.c may include this implementation"
#endif

TC_SCP_result TC_SCP11_authorizations_parse(TC_bytes value, TC_SCP11_authorizations* out)
{
  TC_SCP11_authorizations parsed = {0};
  if (out == NULL || !scp11_span_valid(value) ||
      !scp11_disjoint(value, (TC_bytes){(const uint8_t*)out, sizeof *out}))
    return TC_SCP_ARGUMENT;
  while (value.length != 0) {
    TC_TLV_element template;
    TC_bytes* destination;
    if (!scp11_take_tlv(&value, &template))
      return TC_SCP_INVALID;
    if (tc_tlv_tag_is(&template, 0xe3))
      destination = &parsed.registry;
    else if (tc_tlv_tag_is(&template, 0xef))
      destination = &parsed.system;
    else
      return TC_SCP_UNSUPPORTED;
    if (destination->data != NULL)
      return TC_SCP_INVALID;
    *destination = template.value;
    TC_bytes rules = template.value;
    /* Validate each rule's framing. Rule interpretation depends on the command. */
    while (rules.length != 0) {
      TC_TLV_element rule;
      if (!scp11_take_tlv(&rules, &rule))
        return TC_SCP_INVALID;
    }
  }
  *out = parsed;
  return TC_SCP_OK;
}

TC_SCP_result tc_scp11_x509_extension_parse(TC_bytes oid, int critical, TC_bytes value,
                                            TC_SCP11_x509_extension* out, size_t* work)
{
  static const uint8_t prefix[] = {0x2a, 0x86, 0x48, 0x86, 0xfc, 0x6b,
                                   0x64, 0x00, 0x0a, 0x02, 0x00};
  TC_SCP11_x509_extension parsed = {0};
  TC_TLV_element octets;
  const TC_TLV_limits limits = {value.length, value.length, 1, 1};
  if (out == NULL || !scp11_span_valid(oid) || !scp11_span_valid(value))
    return TC_SCP_ARGUMENT;
  const TC_bytes output = {(const uint8_t*)out, sizeof *out};
  if (!scp11_disjoint(oid, output) || !scp11_disjoint(value, output))
    return TC_SCP_ARGUMENT;
  if (oid.length != sizeof prefix + 1 || memcmp(oid.data, prefix, sizeof prefix) != 0)
    return TC_SCP_UNSUPPORTED;
  const uint8_t object = oid.data[sizeof prefix];
  if (object != 1 && object != 2)
    return TC_SCP_UNSUPPORTED;
  if (work && tc_pki_work_charge(work, value.length) != TC_TLV_OK)
    return TC_SCP_LIMIT;
  if (!critical || tc_tlv_read_definite(value, TC_TLV_DER, &limits, &octets) != TC_TLV_OK ||
      !tc_tlv_tag_is(&octets, 0x04) || octets.encoded.length != value.length)
    return TC_SCP_INVALID;
  if (object == 1) {
    parsed.kind = TC_SCP11_X509_AUTHORIZATION;
    const TC_SCP_result result =
        TC_SCP11_authorizations_parse(octets.value, &parsed.authorizations);
    if (result != TC_SCP_OK)
      return result;
  } else {
    if (octets.value.length == 0)
      return TC_SCP_INVALID;
    parsed.kind = TC_SCP11_X509_SUBJECT_ID;
    parsed.subject_id = octets.value;
  }
  *out = parsed;
  return TC_SCP_OK;
}

TC_SCP_result TC_SCP11_x509_extension_parse(TC_bytes oid, int critical, TC_bytes value,
                                            TC_SCP11_x509_extension* out)
{
  return tc_scp11_x509_extension_parse(oid, critical, value, out, NULL);
}

TC_SCP_result TC_SCP11_authorizations_match_aid(const TC_SCP11_authorizations* rules,
                                                TC_SCP11_aid_rule rule, TC_bytes aid)
{
  TC_bytes fields;
  int matched = 0;
  if (rules == NULL || !scp11_span_valid(aid) || aid.length < 5 || aid.length > 16)
    return TC_SCP_ARGUMENT;
  switch (rule) {
  case TC_SCP11_AID_LEGACY_INSTALL:
  case TC_SCP11_AID_APPLICATION:
  case TC_SCP11_AID_LOAD_FILE:
    fields = rules->registry;
    break;
  case TC_SCP11_AID_DELETE:
  case TC_SCP11_AID_UPGRADE:
    fields = rules->system;
    break;
  default:
    return TC_SCP_ARGUMENT;
  }
  if (!scp11_span_valid(fields))
    return TC_SCP_ARGUMENT;
  while (fields.length != 0) {
    TC_TLV_element element;
    if (!scp11_take_tlv(&fields, &element))
      return TC_SCP_INVALID;
    if (!tc_tlv_tag_is(&element, (uint32_t)rule))
      continue;
    if (element.value.length < 5 || element.value.length > 16)
      return TC_SCP_INVALID;
    matched |= aid.length >= element.value.length &&
               memcmp(aid.data, element.value.data, element.value.length) == 0;
  }
  return matched ? TC_SCP_OK : TC_SCP_INVALID;
}

static TC_result scp11_find_unique_field(TC_bytes fields, uint8_t tag, TC_bytes* value)
{
  *value = (TC_bytes){NULL, 0};
  while (fields.length != 0) {
    TC_TLV_element element;
    if (!scp11_take_tlv(&fields, &element))
      return TC_RESULT_INVALID;
    if (tc_tlv_tag_is(&element, tag)) {
      if (value->data != NULL)
        return TC_RESULT_INVALID;
      *value = element.value;
    }
  }
  return value->data != NULL ? TC_RESULT_OK : TC_RESULT_END;
}

TC_SCP_result TC_SCP11_authorizations_check_privileges(const TC_SCP11_authorizations* rules,
                                                       TC_bytes requested)
{
  TC_bytes allowed;
  if (rules == NULL || requested.length != 3 || !scp11_span_valid(requested) ||
      !scp11_span_valid(rules->registry))
    return TC_SCP_ARGUMENT;
  if (scp11_find_unique_field(rules->registry, 0xc5, &allowed) != TC_RESULT_OK ||
      allowed.length != 3)
    return TC_SCP_INVALID;
  for (size_t i = 0; i < requested.length; ++i)
    if ((requested.data[i] & allowed.data[i]) != requested.data[i])
      return TC_SCP_INVALID;

  /* Byte 1 bit 1 distinguishes the two DAP privilege encodings. */
  if ((requested.data[0] & 0xc0u) == 0xc0u && ((requested.data[0] ^ allowed.data[0]) & 1u))
    return TC_SCP_INVALID;
  return TC_SCP_OK;
}

TC_SCP_result TC_SCP11_authorizations_check_memory(const TC_SCP11_authorizations* rules,
                                                   TC_SCP11_memory_kind kind,
                                                   const uint32_t* effective_grant)
{
  TC_bytes encoded;
  uint32_t ceiling = 0;
  if (rules == NULL || !scp11_span_valid(rules->system) ||
      (kind != TC_SCP11_MEMORY_VOLATILE && kind != TC_SCP11_MEMORY_NONVOLATILE))
    return TC_SCP_ARGUMENT;
  const TC_result result = scp11_find_unique_field(rules->system, (uint8_t)kind, &encoded);
  if (result == TC_RESULT_END)
    return TC_SCP_OK;
  if (result != TC_RESULT_OK || (encoded.length != 2 && encoded.length != 4) ||
      effective_grant == NULL)
    return TC_SCP_INVALID;
  for (size_t i = 0; i < encoded.length; ++i)
    ceiling = (ceiling << 8) | encoded.data[i];
  return *effective_grant <= ceiling ? TC_SCP_OK : TC_SCP_INVALID;
}

static int scp11_take_dgi(TC_bytes* data, TC_bytes* tag)
{
  size_t header = 3;
  size_t length;
  if (data->length < header)
    return 0;
  length = data->data[2];
  if (length == 0xff) {
    header = 5;
    if (data->length < header)
      return 0;
    length = ((size_t)data->data[3] << 8) | data->data[4];
  }
  if (length > data->length - header)
    return 0;
  *tag = (TC_bytes){data->data, 2};
  data->data += header + length;
  data->length -= header + length;
  return 1;
}

static int scp11_store_tag_allowed(TC_bytes allowed, TC_bytes tag, int dgi)
{
  int matched = 0;
  while (allowed.length != 0) {
    TC_bytes candidate;
    if (dgi) {
      if (allowed.length < 2)
        return 0;
      candidate = (TC_bytes){allowed.data, 2};
      allowed.data += 2;
      allowed.length -= 2;
    } else if (tc_tlv_take_iso_tag(&allowed, &candidate) != TC_TLV_OK) {
      return 0;
    }
    matched |= tc_pki_equal(tag, candidate);
  }
  return matched;
}

TC_SCP_result TC_SCP11_authorizations_store_data(const TC_SCP11_authorizations* rules,
                                                 TC_SCP11_store_data_format format, TC_bytes data)
{
  TC_bytes allowed;
  const int dgi = format == TC_SCP11_STORE_DATA_DGI;
  if (rules == NULL || !scp11_span_valid(data) || !scp11_span_valid(rules->system) ||
      (!dgi && format != TC_SCP11_STORE_DATA_TLV))
    return TC_SCP_ARGUMENT;
  if (scp11_find_unique_field(rules->system, dgi ? 0x8b : 0x8c, &allowed) != TC_RESULT_OK ||
      allowed.length == 0 || data.length == 0)
    return TC_SCP_INVALID;
  while (data.length != 0) {
    TC_bytes tag;
    if (dgi) {
      if (!scp11_take_dgi(&data, &tag))
        return TC_SCP_INVALID;
    } else {
      TC_TLV_element element;
      if (!scp11_take_tlv(&data, &element))
        return TC_SCP_INVALID;
      tag = (TC_bytes){element.encoded.data, element.header.tag_length};
    }
    if (!scp11_store_tag_allowed(allowed, tag, dgi))
      return TC_SCP_INVALID;
  }
  return TC_SCP_OK;
}

#endif
