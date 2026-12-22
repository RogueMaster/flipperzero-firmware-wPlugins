/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include <tiny_crypto/common.h>
#if TC_ENABLE_TLV
#include "internal.h"
#include "tlv_internal.h"
#include <string.h>

TC_TLV_result tc_tlv_check_profile(TC_TLV_profile profile)
{
  if (!tc_tlv_valid_profile(profile))
    return TC_TLV_ARGUMENT;
#if !TC_TLV_ENABLE_BER
  if (profile == TC_TLV_BER)
    return TC_TLV_UNSUPPORTED;
#endif
  return TC_TLV_OK;
}

TC_TLV_result tc_tlv_config(TC_TLV_profile profile, const TC_TLV_limits* limits)
{
  return limits ? tc_tlv_check_profile(profile) : TC_TLV_ARGUMENT;
}

int tc_tlv_padding(TC_TLV_profile profile, uint8_t byte)
{
  return ((profile == TC_TLV_ISO7816_PAD_ZERO || profile == TC_TLV_ISO7816_PAD_ZERO_FF) &&
          byte == 0) ||
         (profile == TC_TLV_ISO7816_PAD_ZERO_FF && byte == 0xff);
}

static TC_TLV_result read_tag(const uint8_t* data, size_t length, int iso, tc_tlv_wide_header* h)
{
  size_t p = 0;
  uint8_t b;
  if (!length)
    return TC_TLV_MORE;
  b = data[p++];
  if (!b || (iso && b == 0xff))
    return TC_TLV_INVALID;
  h->tag_class = (uint8_t)(b >> 6);
  h->constructed = (uint8_t)((b >> 5) & 1);
  h->number = b & 31;
  if (h->number == 31) {
    h->number = 0;
    do {
      if (p == length)
        return TC_TLV_MORE;
      if (p == TC_TLV_TAG_BYTES || (iso && p == 3))
        return TC_TLV_LIMIT;
      b = data[p++];
      if (p == 2 && !(b & 127))
        return TC_TLV_INVALID;
      if (h->number > (UINT32_MAX - (uint32_t)(b & 127)) / 128)
        return TC_TLV_LIMIT;
      h->number = h->number * 128 + (uint32_t)(b & 127);
    } while (b & 128);
    if (h->number < 31)
      return TC_TLV_INVALID;
  }
  /* Universal tag zero is EOC, handled only by the BER traversal engine. */
  if (!h->tag_class && !h->number)
    return TC_TLV_INVALID;
  h->tag_length = (uint8_t)p;
  return TC_TLV_OK;
}

#if TC_SCP_ENABLE_11
TC_TLV_result tc_tlv_take_iso_tag(TC_bytes* input, TC_bytes* tag)
{
  tc_tlv_wide_header header;
  TC_TLV_result result = read_tag(input->data, input->length, 1, &header);
  if (result == TC_TLV_OK) {
    *tag = (TC_bytes){input->data, header.tag_length};
    input->data += header.tag_length;
    input->length -= header.tag_length;
  }
  return result;
}
#endif

#if TC_TLV_ENCODE_PROFILES
TC_TLV_result tc_tlv_check_tag(TC_bytes tag, TC_TLV_profile profile)
{
  tc_tlv_wide_header header;
  const int iso = profile != TC_TLV_DER && profile != TC_TLV_BER;
  if (!tc_internal_span_valid(tag.data, tag.length))
    return TC_TLV_ARGUMENT;
  TC_TLV_result result = read_tag(tag.data, tag.length, iso, &header);
  if (result == TC_TLV_MORE || (result == TC_TLV_OK && header.tag_length != tag.length))
    return TC_TLV_INVALID;
  return result;
}
#endif

TC_TLV_result tc_tlv_header_read(const uint8_t* data, size_t length, TC_TLV_profile profile,
                                 size_t length_octets, uint64_t max_value, tc_tlv_wide_header* out)
{
  tc_tlv_wide_header h;
  size_t p, n, i;
  uint8_t b;
  int iso = profile != TC_TLV_DER && profile != TC_TLV_BER;
  if (!out || (!data && length))
    return TC_TLV_ARGUMENT;
  if (!length_octets || length_octets > sizeof(uint64_t))
    return TC_TLV_ARGUMENT;
  memset(&h, 0, sizeof h);
  TC_TLV_result result = read_tag(data, length, iso, &h);
  if (result != TC_TLV_OK)
    return result;
  p = h.tag_length;
  memcpy(h.tag, data, p);
  if (p == length)
    return TC_TLV_MORE;
  b = data[p++];
  if (b == 0xff)
    return TC_TLV_INVALID;
  if (b == 0x80) {
#if TC_TLV_ENABLE_BER
    if (profile != TC_TLV_BER || !h.constructed)
      return TC_TLV_INVALID;
    h.indefinite = 1;
#else
    return TC_TLV_INVALID;
#endif
  } else if (b & 128) {
    n = b & 127;
    /* ISO/IEC 7816-4:2020 6.3 c) allows one to five length bytes, so a wider
     * ISO length field is malformed. */
    if (iso && n > 4)
      return TC_TLV_INVALID;
    /* Limit work before reading length octets. BER and ISO allow
     * non-shortest lengths (X.690 8.1.3.5), so the width is capped. */
    if (n > length_octets)
      return TC_TLV_LIMIT;
    if (n > length - p)
      return TC_TLV_MORE;
    if (profile == TC_TLV_DER && data[p] == 0)
      return TC_TLV_INVALID;
    for (i = 0; i < n; ++i) {
      if (h.length > (UINT64_MAX - data[p]) / 256)
        return TC_TLV_LIMIT;
      h.length = h.length * 256 + data[p++];
    }
    if (profile == TC_TLV_DER && h.length < 128)
      return TC_TLV_INVALID;
  } else
    h.length = b;
  if (h.length > max_value)
    return TC_TLV_LIMIT;
  h.header_length = (uint8_t)p;
  *out = h;
  return TC_TLV_OK;
}

TC_TLV_result tc_tlv_header_parse(const uint8_t* data, size_t length, TC_TLV_profile profile,
                                  size_t max_value, TC_TLV_header* out)
{
  tc_tlv_wide_header wide;
  TC_TLV_result result =
      tc_tlv_header_read(data, length, profile, sizeof(size_t), max_value, &wide);
  if (result != TC_TLV_OK)
    return result;
  TC_TLV_header parsed;
  memset(&parsed, 0, sizeof parsed);
  parsed.length = (size_t)wide.length;
  parsed.number = wide.number;
  memcpy(parsed.tag, wide.tag, sizeof parsed.tag);
  parsed.tag_length = wide.tag_length;
  parsed.header_length = wide.header_length;
  parsed.tag_class = wide.tag_class;
  parsed.constructed = wide.constructed;
  parsed.indefinite = wide.indefinite;
  *out = parsed;
  return TC_TLV_OK;
}

#if TC_TLV_HEADER_PROFILES || TC_TLV_NEEDS_DEFINITE || TC_TLV_NEEDS_TREE
TC_TLV_result tc_tlv_read_header(TC_bytes input, TC_TLV_profile profile,
                                 const TC_TLV_limits* limits, TC_TLV_header* out)
{
  TC_TLV_result result = tc_tlv_config(profile, limits);
  if (result != TC_TLV_OK)
    return result;
  if (!out || (!input.data && input.length))
    return TC_TLV_ARGUMENT;
  if (input.length > limits->max_input)
    return TC_TLV_LIMIT;
  return tc_tlv_header_parse(input.data, input.length, profile, limits->max_value, out);
}
#endif

#if TC_TLV_NEEDS_DEFINITE
TC_TLV_result tc_tlv_read_definite(TC_bytes input, TC_TLV_profile profile,
                                   const TC_TLV_limits* limits, TC_TLV_element* out)
{
  TC_TLV_element e;
  TC_TLV_result result;
  if (!out)
    return TC_TLV_ARGUMENT;
  result = tc_tlv_read_header(input, profile, limits, &e.header);
  if (result != TC_TLV_OK)
    return result;
  if (e.header.indefinite)
    return TC_TLV_UNSUPPORTED;
  /* Subtract only after header_read proved that the header fits. Computing
   * header + value first could wrap before the bounds check on small MCUs. */
  if (e.header.length > input.length - e.header.header_length)
    return TC_TLV_MORE;
  e.encoded.data = input.data;
  e.encoded.length = e.header.header_length + e.header.length;
  e.value.data = input.data + e.header.header_length;
  e.value.length = e.header.length;
  *out = e;
  return TC_TLV_OK;
}
#endif

#if TC_TLV_NEEDS_CURSOR
TC_TLV_result tc_tlv_reader_init(TC_TLV_reader* reader, TC_bytes input, TC_TLV_profile profile,
                                 const TC_TLV_limits* limits)
{
  TC_TLV_reader r;
  TC_TLV_result result = tc_tlv_config(profile, limits);
  if (result != TC_TLV_OK)
    return result;
  /* next rewrites the reader while it reads input. */
  if (!reader || (!input.data && input.length) ||
      !tc_internal_ranges_disjoint(reader, sizeof *reader, input.data, input.length))
    return TC_TLV_ARGUMENT;
  if (input.length > limits->max_input)
    return TC_TLV_LIMIT;
  memset(&r, 0, sizeof r);
  r.input = input;
  r.profile = profile;
  r.limits = *limits;
  r.root = 1;
  *reader = r;
  return TC_TLV_OK;
}

static int tlv_span_contains(TC_bytes input, TC_bytes span)
{
  /* Compare by offset so the containment test never forms an out-of-range pointer. */
  if (!input.data || !span.data || (uintptr_t)span.data < (uintptr_t)input.data)
    return 0;
  const uintptr_t offset = (uintptr_t)span.data - (uintptr_t)input.data;
  return offset <= input.length && span.length <= input.length - offset;
}

TC_TLV_result tc_tlv_reader_child(TC_TLV_reader* child, const TC_TLV_reader* parent,
                                  const TC_TLV_element* element)
{
  TC_TLV_reader r;
  if (!child || !parent || !element || (!parent->input.data && parent->input.length) ||
      (element->value.length && !tlv_span_contains(parent->input, element->value)))
    return TC_TLV_ARGUMENT;
  /* root stays zero. ISO/IEC 7816-4:2020 section 6.4: a template is nested DOs
   * without padding. */
  memset(&r, 0, sizeof r);
  r.input = element->value;
  r.profile = parent->profile;
  r.limits = parent->limits;
  *child = r;
  return TC_TLV_OK;
}

TC_TLV_result tc_tlv_next(TC_TLV_reader* reader, TC_TLV_element* out)
{
  TC_TLV_element e;
  TC_TLV_result result;
  size_t p;
  if (!reader || !out || reader->offset > reader->input.length ||
      (!reader->input.data && reader->input.length))
    return TC_TLV_ARGUMENT;
  p = reader->offset;
  /* ISO/IEC 7816-4:2020 section 8.1.2 permits padding between root DOs only. */
  while (reader->root && p < reader->input.length &&
         tc_tlv_padding(reader->profile, reader->input.data[p]))
    ++p;
  if (p == reader->input.length) {
    reader->offset = p;
    return TC_TLV_END;
  }
  if (reader->elements >= reader->limits.max_elements)
    return TC_TLV_LIMIT;
  result = tc_tlv_read_definite((TC_bytes){reader->input.data + p, reader->input.length - p},
                                reader->profile, &reader->limits, &e);
  /* A child template is a complete value, so a truncated element is malformed. */
  if (result == TC_TLV_MORE && !reader->root)
    return TC_TLV_INVALID;
  if (result != TC_TLV_OK)
    return result;
  /* Commit together so callers can retry a short read without losing position. */
  reader->offset = p + e.encoded.length;
  ++reader->elements;
  *out = e;
  return TC_TLV_OK;
}
#endif

#if TC_TLV_HEADER_PROFILES
TC_TLV_result TC_TLV_header_read(TC_bytes input, TC_TLV_profile profile,
                                 const TC_TLV_limits* limits, TC_TLV_header* out)
{
  TC_TLV_result result = tc_tlv_public_profile(profile, TC_TLV_HEADER_PROFILES);
  return result == TC_TLV_OK ? tc_tlv_read_header(input, profile, limits, out) : result;
}
#endif

#if TC_TLV_READ_PROFILES
TC_TLV_result TC_TLV_read(TC_bytes input, TC_TLV_profile profile, const TC_TLV_limits* limits,
                          TC_TLV_element* out)
{
  TC_TLV_result result = tc_tlv_public_profile(profile, TC_TLV_READ_PROFILES);
  return result == TC_TLV_OK ? tc_tlv_read_definite(input, profile, limits, out) : result;
}
#endif

#if TC_TLV_CURSOR_PROFILES
TC_TLV_result TC_TLV_reader_init(TC_TLV_reader* reader, TC_bytes input, TC_TLV_profile profile,
                                 const TC_TLV_limits* limits)
{
  TC_TLV_result result = tc_tlv_public_profile(profile, TC_TLV_CURSOR_PROFILES);
  return result == TC_TLV_OK ? tc_tlv_reader_init(reader, input, profile, limits) : result;
}

TC_TLV_result TC_TLV_reader_child(TC_TLV_reader* child, const TC_TLV_reader* parent,
                                  const TC_TLV_element* element)
{
#if TC_TLV_CURSOR_PROFILES != TC_TLV_PROFILES_ALL_ENABLED
  if (parent) {
    TC_TLV_result result = tc_tlv_public_profile(parent->profile, TC_TLV_CURSOR_PROFILES);
    if (result != TC_TLV_OK)
      return result;
  }
#endif
  if (!parent || !element || !element->header.constructed || element->header.indefinite ||
      !element->encoded.length || !tlv_span_contains(parent->input, element->encoded) ||
      !tlv_span_contains(element->encoded, element->value))
    return TC_TLV_ARGUMENT;
  return tc_tlv_reader_child(child, parent, element);
}

TC_TLV_result TC_TLV_next(TC_TLV_reader* reader, TC_TLV_element* out)
{
#if TC_TLV_CURSOR_PROFILES != TC_TLV_PROFILES_ALL_ENABLED
  if (reader) {
    TC_TLV_result result = tc_tlv_public_profile(reader->profile, TC_TLV_CURSOR_PROFILES);
    if (result != TC_TLV_OK)
      return result;
  }
#endif
  return tc_tlv_next(reader, out);
}
#endif
#endif
