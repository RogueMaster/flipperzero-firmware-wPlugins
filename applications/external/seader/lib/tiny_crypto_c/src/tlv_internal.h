/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_TLV_INTERNAL_H_
#define TC_TLV_INTERNAL_H_
#include <tiny_crypto/tlv.h>
#include <string.h>

/* Universal constructed identifiers, including the constructed bit. */
enum { TC_ASN1_SEQUENCE = 0x30, TC_ASN1_SET = 0x31 };

/* Typed readers keep their framing providers when the generic API is off. */
#define TC_TLV_NEEDS_CURSOR                                                                        \
  (TC_TLV_CURSOR_PROFILES || TC_ENABLE_DER || TC_ENABLE_PIV_COMMAND || TC_ENABLE_PIV_CHUID ||      \
   TC_ENABLE_PIV_OBJECTS || TC_PIV_NEEDS_CARD_OBJECTS || TC_PIV_NEEDS_CERTIFICATE_READ ||          \
   TC_PIV_NEEDS_PRINTED || TC_PIV_NEEDS_SECURITY || TC_ENABLE_TWIC_TPK)
#define TC_TLV_NEEDS_WALK                                                                          \
  (TC_TLV_WALK_PROFILES || TC_X509_NEEDS_GENERAL_READER || TC_ENABLE_EAC_CVC_READ ||               \
   TC_ENABLE_EAC_CVC_PUBLIC_KEY || TC_ENABLE_PIV_COMMAND || TC_ENABLE_TRUST_ANCHOR_FORMAT ||       \
   TC_ENABLE_LDS || TC_CMS_NEEDS_READERS || TC_X509_NEEDS_CRL_READ || TC_ENABLE_PIV_OBJECTS)
#define TC_TLV_NEEDS_TREE (TC_TLV_TREE_PROFILES || TC_ENABLE_DER)
#define TC_TLV_NEEDS_DEFINITE                                                                      \
  (TC_TLV_READ_PROFILES || TC_TLV_NEEDS_CURSOR || TC_PIV_NEEDS_DISCOVERY_READ || TC_SCP_ENABLE_11)
#define TC_TLV_HAS_STREAM (TC_TLV_ENABLE_STREAM && TC_TLV_STREAM_PROFILES)

typedef struct {
  uint64_t length;
  uint32_t number;
  uint8_t tag[TC_TLV_TAG_BYTES];
  uint8_t tag_length, header_length, tag_class, constructed, indefinite;
} tc_tlv_wide_header;

/* Shared framing checks for address-sized buffers and wide storage offsets. */
TC_TLV_result tc_tlv_header_read(const uint8_t* data, size_t length, TC_TLV_profile profile,
                                 size_t length_octets, uint64_t max_value, tc_tlv_wide_header* out);
/* Address-sized header read after the caller validated profile, limits and
 * pointers once. Returns the TC_TLV_header_read framing results. */
TC_TLV_result tc_tlv_header_parse(const uint8_t* data, size_t length, TC_TLV_profile profile,
                                  size_t max_value, TC_TLV_header* out);
TC_TLV_result tc_tlv_config(TC_TLV_profile profile, const TC_TLV_limits* limits);
TC_TLV_result tc_tlv_check_profile(TC_TLV_profile profile);
int tc_tlv_padding(TC_TLV_profile profile, uint8_t byte);
#if TC_SCP_ENABLE_11
TC_TLV_result tc_tlv_take_iso_tag(TC_bytes* input, TC_bytes* tag);
#endif
#if TC_TLV_ENCODE_PROFILES
TC_TLV_result tc_tlv_check_tag(TC_bytes tag, TC_TLV_profile profile);
#endif

static inline int tc_tlv_valid_profile(TC_TLV_profile profile)
{
  /* DER is zero. Unsigned conversion also rejects negative values on signed-enum targets. */
  return (unsigned)profile <= TC_TLV_ISO7816_PAD_ZERO_FF;
}

static inline TC_TLV_result tc_tlv_public_profile(TC_TLV_profile profile, unsigned mask)
{
  if (mask == TC_TLV_PROFILES_ALL_ENABLED)
    return TC_TLV_OK;
  if (!tc_tlv_valid_profile(profile))
    return TC_TLV_ARGUMENT;
  return (mask & (1u << profile)) ? TC_TLV_OK : TC_TLV_UNSUPPORTED;
}

/* Validated header, element and sibling access shared by typed parsers. */
TC_TLV_result tc_tlv_read_header(TC_bytes input, TC_TLV_profile profile,
                                 const TC_TLV_limits* limits, TC_TLV_header* out);
TC_TLV_result tc_tlv_read_definite(TC_bytes input, TC_TLV_profile profile,
                                   const TC_TLV_limits* limits, TC_TLV_element* out);
TC_TLV_result tc_tlv_reader_init(TC_TLV_reader* reader, TC_bytes input, TC_TLV_profile profile,
                                 const TC_TLV_limits* limits);
TC_TLV_result tc_tlv_reader_child(TC_TLV_reader* child, const TC_TLV_reader* parent,
                                  const TC_TLV_element* element);
TC_TLV_result tc_tlv_next(TC_TLV_reader* reader, TC_TLV_element* out);

/* Whole-tree parsing for the public TLV API and typed object readers. */
TC_TLV_result tc_tlv_walk(TC_bytes input, TC_TLV_profile profile, const TC_TLV_limits* limits,
                          TC_TLV_frames frames, TC_TLV_visit visit, void* user);
TC_TLV_result tc_tlv_read_tree(TC_bytes input, TC_TLV_profile profile, const TC_TLV_limits* limits,
                               TC_TLV_frames frames, TC_TLV_element* out);

/* 1 when the tag bytes encode expected, written as its big-endian bytes: one
 * byte up to FF, two up to FFFF, else three (TC_TLV_TAG_BYTES). */
static inline int tc_tlv_tag_bytes_is(const uint8_t* tag, size_t tag_length, uint32_t expected)
{
  const size_t length = expected <= 0xffu ? 1u : expected <= 0xffffu ? 2u : 3u;
  if (tag_length != length)
    return 0;
  for (size_t i = 0; i < length; ++i)
    if (tag[i] != (uint8_t)(expected >> (8u * (length - 1u - i))))
      return 0;
  return 1;
}

/* 1 when element carries the tag expected, as tc_tlv_tag_bytes_is. */
static inline int tc_tlv_tag_is(const TC_TLV_element* element, uint32_t expected)
{
  return tc_tlv_tag_bytes_is(element->header.tag, element->header.tag_length, expected);
}

/* 1 when element carries exactly the tag bytes of tag. */
static inline int tc_tlv_tag_matches(const TC_TLV_element* element, TC_bytes tag)
{
  return element->header.tag_length == tag.length &&
         memcmp(element->header.tag, tag.data, tag.length) == 0;
}

/* Only source-backed CRLs write lengths wider than an address. */
#if TC_X509_NEEDS_CRL_READ
typedef uint64_t tc_tlv_output_length;
#else
typedef size_t tc_tlv_output_length;
#endif

/* Octets after the initial length byte for a long-form length. */
static inline size_t tc_tlv_long_form_octets(tc_tlv_output_length value_length)
{
  size_t octets = 0;
  for (tc_tlv_output_length value = value_length; value; value >>= 8)
    ++octets;
  return octets;
}

/* X.690 sections 8.1.3 and 10.1. The caller reserves the length field.
 * Streamed CRL offsets can exceed the target's address space. */
static inline uint8_t* tc_tlv_length_write(uint8_t* out, tc_tlv_output_length value_length)
{
  if (value_length <= 0x7f) {
    *out++ = (uint8_t)value_length;
    return out;
  }
  const size_t octets = tc_tlv_long_form_octets(value_length);
  *out++ = (uint8_t)(0x80u | octets);
  for (size_t i = octets; i; --i) {
    out[i - 1] = (uint8_t)value_length;
    value_length >>= 8;
  }
  return out + octets;
}

/* Size of a TLV header with a tag of tag_length bytes and the minimal
 * definite length field for value_length (X.690 8.1.3, DER 10.1, ISO/IEC
 * 7816-4 6.3). The length field takes one to four octets, so value_length is
 * at most FFFFFF. Returns 0 for a tag outside 1..TC_TLV_TAG_BYTES bytes or a
 * longer value. */
size_t tc_tlv_header_size(size_t tag_length, size_t value_length);
/* Write the tag bytes and the minimal length field and return the byte after
 * the header. The caller checked tc_tlv_header_size and provides that many
 * bytes at out. tag and out must not overlap. */
uint8_t* tc_tlv_header_write(uint8_t* out, const uint8_t* tag, size_t tag_length,
                             size_t value_length);
#endif
