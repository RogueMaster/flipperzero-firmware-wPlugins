/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Work-bounded TLV tree readers shared by the certificate, CMS and card
 * object parsers. */
#include <tiny_crypto/common.h>
#include "der_internal.h"
#include "tlv_internal.h"
#if TC_ENABLE_DER && TC_DER_NEEDS_PKI_TREE
#include "pki_tree_internal.h"

TC_TLV_result tc_pki_tree_read(TC_bytes input, TC_TLV_profile profile, const TC_TLV_limits* limits,
                               const tc_pki_tree_workspace* workspace, TC_TLV_element* out)
{
  TC_TLV_element parsed;
  TC_TLV_result result;
  size_t allowance;
  if (!workspace || !workspace->work || !out)
    return TC_TLV_ARGUMENT;
  allowance = input.length < *workspace->work ? input.length : *workspace->work;
  *workspace->work -= allowance;
  result = tc_tlv_read_tree((TC_bytes){input.data, allowance}, profile, limits,
                            (TC_TLV_frames){workspace->frames, workspace->capacity}, &parsed);
  if (result == TC_TLV_MORE && allowance < input.length)
    return TC_TLV_LIMIT;
  if (result != TC_TLV_OK)
    return result;
  *workspace->work += allowance - parsed.encoded.length;
  *out = parsed;
  return TC_TLV_OK;
}

TC_TLV_result tc_pki_tree_next(TC_TLV_reader* reader, const tc_pki_tree_workspace* workspace,
                               TC_TLV_element* out)
{
  TC_TLV_element parsed;
  TC_TLV_result result;
  if (!reader || !out || reader->offset > reader->input.length ||
      (reader->input.length && !reader->input.data))
    return TC_TLV_ARGUMENT;
  if (tc_pki_end(reader))
    return TC_TLV_END;
  if (reader->elements >= reader->limits.max_elements)
    return TC_TLV_LIMIT;
  result = tc_pki_tree_read(
      (TC_bytes){reader->input.data + reader->offset, reader->input.length - reader->offset},
      reader->profile, &reader->limits, workspace, &parsed);
  if (result != TC_TLV_OK)
    return result;
  reader->offset += parsed.encoded.length;
  ++reader->elements;
  *out = parsed;
  return TC_TLV_OK;
}

TC_TLV_result tc_pki_tree_field(TC_TLV_reader* reader, unsigned tag,
                                const tc_pki_tree_workspace* workspace, TC_TLV_element* out)
{
  TC_TLV_result result = tc_pki_tree_next(reader, workspace, out);
  if (result != TC_TLV_OK)
    return result == TC_TLV_END ? TC_TLV_INVALID : result;
  return tc_tlv_tag_is(out, tag) ? TC_TLV_OK : TC_TLV_INVALID;
}

TC_TLV_result tc_pki_tree_open(TC_bytes input, unsigned tag, TC_TLV_profile profile,
                               const TC_TLV_limits* limits, const tc_pki_tree_workspace* workspace,
                               TC_TLV_reader* out)
{
  TC_TLV_element outer;
  TC_TLV_result result = tc_pki_tree_read(input, profile, limits, workspace, &outer);
  if (result != TC_TLV_OK)
    return result;
  if (!tc_tlv_tag_is(&outer, tag) || !outer.header.constructed ||
      outer.encoded.length != input.length)
    return TC_TLV_INVALID;
  return tc_tlv_reader_init(out, outer.value, profile, limits);
}

TC_TLV_result tc_pki_tree_oid_value(TC_bytes input, unsigned tag, TC_TLV_profile profile,
                                    const TC_TLV_limits* limits,
                                    const tc_pki_tree_workspace* workspace, tc_pki_oid_value* out)
{
  TC_TLV_reader fields;
  TC_TLV_element element;
  tc_pki_oid_value parsed = {{NULL, 0}, {NULL, 0}};
  TC_TLV_result result;
  if (!out)
    return TC_TLV_ARGUMENT;
  result = tc_pki_tree_open(input, tag, profile, limits, workspace, &fields);
  if (result != TC_TLV_OK)
    return result;
  result = tc_pki_tree_field(&fields, 6, workspace, &element);
  if (result != TC_TLV_OK)
    return result;
  result = tc_der_oid_contents(element.value);
  if (result != TC_TLV_OK)
    return result;
  parsed.oid = element.value;
  if (!tc_pki_end(&fields)) {
    result = tc_pki_tree_next(&fields, workspace, &element);
    if (result != TC_TLV_OK)
      return result;
    if (!tc_pki_end(&fields))
      return TC_TLV_INVALID;
    parsed.value = element.encoded;
  }
  *out = parsed;
  return TC_TLV_OK;
}

TC_TLV_result tc_pki_tree_algorithm(TC_bytes input, TC_TLV_profile profile,
                                    const TC_TLV_limits* limits,
                                    const tc_pki_tree_workspace* workspace, TC_DER_algorithm* out)
{
  tc_pki_oid_value parsed;
  TC_TLV_result result;
  if (!out)
    return TC_TLV_ARGUMENT;
  result = tc_pki_tree_oid_value(input, TC_ASN1_SEQUENCE, profile, limits, workspace, &parsed);
  if (result != TC_TLV_OK)
    return result;
  *out = (TC_DER_algorithm){parsed.oid, parsed.value};
  return TC_TLV_OK;
}
#endif
