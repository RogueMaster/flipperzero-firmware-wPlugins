/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include <tiny_crypto/common.h>
#include "tlv_internal.h"
#if TC_PIV_NEEDS_SECURITY
#include <tiny_crypto/lds.h>
#include "internal.h"
#include "piv_container_internal.h"
#include "piv_security_internal.h"

enum { MAPPING_RECORD_BYTES = 3, SECURITY_OBJECT_CONTAINER = 0x9000 };

static int mapping_has_records(TC_bytes mapping)
{
  return mapping.data && mapping.length && mapping.length % MAPPING_RECORD_BYTES == 0 &&
         mapping.length <= TC_LDS_MAX_GROUPS * MAPPING_RECORD_BYTES;
}

static uint16_t mapping_container(const uint8_t* record)
{
  return (uint16_t)((uint16_t)record[1] << 8 | record[2]);
}

static int mapping_fields_valid(uint8_t group, uint16_t container)
{
  /* The Security Object cannot include a digest of itself. */
  return group != 0 && group <= TC_LDS_MAX_GROUPS && container != SECURITY_OBJECT_CONTAINER;
}

#if TC_PIV_ENABLE_SECURITY || TC_ENABLE_PIV_CARD_CHECK
TC_TLV_result tc_piv_security_mapping_at(TC_bytes mapping, size_t index,
                                         tc_piv_security_mapping_entry* entry)
{
  if (!entry || !tc_internal_span_valid(mapping.data, mapping.length) ||
      !tc_internal_ranges_disjoint(mapping.data, mapping.length, entry, sizeof *entry))
    return TC_TLV_ARGUMENT;
  if (!mapping_has_records(mapping))
    return TC_TLV_INVALID;
  if (index >= mapping.length / MAPPING_RECORD_BYTES)
    return TC_TLV_END;
  const uint8_t* record = mapping.data + index * MAPPING_RECORD_BYTES;
  const tc_piv_security_mapping_entry decoded = {record[0], mapping_container(record)};
  if (!mapping_fields_valid(decoded.group, decoded.container))
    return TC_TLV_INVALID;
  *entry = decoded;
  return TC_TLV_OK;
}
#endif

static TC_TLV_result security_mapping(TC_bytes mapping, uint16_t container, uint16_t* groups,
                                      unsigned* number)
{
  uint16_t present = 0;
  unsigned selected = 0;
  if (!mapping_has_records(mapping))
    return TC_TLV_INVALID;
  for (size_t i = 0; i < mapping.length; i += MAPPING_RECORD_BYTES) {
    const uint8_t* record = mapping.data + i;
    const uint8_t group = record[0];
    const uint16_t id = mapping_container(record);
    if (!mapping_fields_valid(group, id))
      return TC_TLV_INVALID;
    const uint16_t bit = (uint16_t)(1u << (group - 1));
    if (present & bit)
      return TC_TLV_INVALID;
    present |= bit;
    /* At most 16 records. Rescanning avoids a separate container index. */
    for (size_t j = 0; j < i; j += MAPPING_RECORD_BYTES)
      if (id == mapping_container(mapping.data + j))
        return TC_TLV_INVALID;
    if (id == container)
      selected = group;
  }
  *groups = present;
  if (number)
    *number = selected;
  return TC_TLV_OK;
}

TC_TLV_result tc_piv_security_read(TC_bytes encoded, TC_PIV_security_encoding encoding,
                                   TC_PIV_security_object* out)
{
  enum { MAPPING_TAG = 0xba, CMS_TAG = 0xbb, CHECK_TAG = 0xfe, FIELD_COUNT = 3 };
  static const uint8_t tags[FIELD_COUNT] = {MAPPING_TAG, CMS_TAG, CHECK_TAG};
  const TC_TLV_limits limits = {SIZE_MAX, SIZE_MAX, FIELD_COUNT, 1};
  TC_PIV_security_object parsed = {{NULL, 0}, {NULL, 0}, 0};
  TC_TLV_reader reader;
  TC_TLV_element field;
  if (!out || (!encoded.data && encoded.length) ||
      (encoding != TC_PIV_SECURITY_CONTENTS && encoding != TC_PIV_SECURITY_CONTAINER) ||
      !tc_internal_ranges_disjoint(encoded.data, encoded.length, out, sizeof *out))
    return TC_TLV_ARGUMENT;
  TC_TLV_result result;
  if (encoding == TC_PIV_SECURITY_CONTAINER) {
    result = tc_piv_container_contents(encoded, &limits, &encoded);
    if (result != TC_TLV_OK)
      return result;
  }
  result = tc_tlv_reader_init(&reader, encoded, TC_TLV_ISO7816, &limits);
  if (result != TC_TLV_OK)
    return result;
  /* These tags carry opaque values despite their ASN.1 constructed bits. */
  for (size_t i = 0; i < FIELD_COUNT; ++i) {
    result = tc_tlv_next(&reader, &field);
    if (result != TC_TLV_OK)
      return result == TC_TLV_END ? TC_TLV_INVALID : result;
    if (field.header.tag_length != 1 || field.header.tag[0] != tags[i])
      return TC_TLV_INVALID;
    if (i == 0)
      parsed.mapping = field.value;
    else if (i == 1) {
      if (!field.value.length)
        return TC_TLV_INVALID;
      parsed.cms = field.value;
    } else if (field.value.length)
      return TC_TLV_INVALID;
  }
  if (reader.offset != encoded.length)
    return TC_TLV_INVALID;
  result = security_mapping(parsed.mapping, 0, &parsed.groups, NULL);
  if (result != TC_TLV_OK)
    return result;
  *out = parsed;
  return TC_TLV_OK;
}

#if TC_PIV_ENABLE_SECURITY
TC_TLV_result TC_PIV_security_read(TC_bytes encoded, TC_PIV_security_encoding encoding,
                                   TC_PIV_security_object* out)
{
  return tc_piv_security_read(encoded, encoding, out);
}
#endif

TC_TLV_result tc_piv_security_group_find(const TC_PIV_security_object* object, uint16_t container,
                                         unsigned* number)
{
  uint16_t groups;
  unsigned selected;
  if (!object || !number ||
      !tc_internal_ranges_disjoint(object, sizeof *object, number, sizeof *number) ||
      !tc_internal_ranges_disjoint(object->mapping.data, object->mapping.length, number,
                                   sizeof *number) ||
      !tc_internal_ranges_disjoint(object->cms.data, object->cms.length, number, sizeof *number))
    return TC_TLV_ARGUMENT;
  TC_TLV_result result = security_mapping(object->mapping, container, &groups, &selected);
  if (result != TC_TLV_OK)
    return result;
  if (groups != object->groups)
    return TC_TLV_INVALID;
  if (!selected)
    return TC_TLV_END;
  *number = selected;
  return TC_TLV_OK;
}

#if TC_ENABLE_PIV_OBJECTS && TC_PIV_ENABLE_SECURITY
TC_TLV_result TC_PIV_security_group_find(const TC_PIV_security_object* object, uint16_t container,
                                         unsigned* number)
{
  return tc_piv_security_group_find(object, container, number);
}
#endif
#endif
