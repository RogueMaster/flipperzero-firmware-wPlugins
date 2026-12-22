/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include "piv_cbeff_internal.h"
#if TC_PIV_NEEDS_CBEFF_READ
#include "pki_storage_internal.h"

TC_TLV_result tc_piv_cbeff_read(TC_bytes encoded, TC_PIV_CBEFF* out)
{
  enum {
    HEADER_BYTES = 88,
    HEADER_VERSION = 3,
    RECORD_LENGTH_OFFSET = 2,
    RECORD_LENGTH_BYTES = 4,
    SIGNATURE_LENGTH_OFFSET = 6,
    FASCN_OFFSET = 59,
    FASCN_BYTES = 25
  };
  TC_bytes input, output;
  if (!out || tc_pki_storage_span(encoded.data, encoded.length, 1, &input) != TC_TLV_OK ||
      tc_pki_storage_span(out, 1, sizeof *out, &output) != TC_TLV_OK ||
      !tc_internal_ranges_disjoint(input.data, input.length, output.data, output.length))
    return TC_TLV_ARGUMENT;
  if (encoded.length < HEADER_BYTES)
    return TC_TLV_INVALID;
  if (encoded.data[0] != HEADER_VERSION)
    return TC_TLV_UNSUPPORTED;
  uint32_t record_bytes = 0;
  for (size_t i = 0; i < RECORD_LENGTH_BYTES; ++i)
    record_bytes = (record_bytes << 8) | encoded.data[RECORD_LENGTH_OFFSET + i];
  const size_t signature_bytes = tc_internal_load_be16(encoded.data + SIGNATURE_LENGTH_OFFSET);
  if (!record_bytes || !signature_bytes || record_bytes > encoded.length - HEADER_BYTES ||
      signature_bytes != encoded.length - HEADER_BYTES - record_bytes)
    return TC_TLV_INVALID;
  const size_t signed_bytes = HEADER_BYTES + (size_t)record_bytes;
  const TC_PIV_CBEFF parsed = {{encoded.data, signed_bytes},
                               {encoded.data + HEADER_BYTES, (size_t)record_bytes},
                               {encoded.data + signed_bytes, signature_bytes},
                               {encoded.data + FASCN_OFFSET, FASCN_BYTES}};
  *out = parsed;
  return TC_TLV_OK;
}

#if TC_PIV_ENABLE_CBEFF_READ
TC_TLV_result TC_PIV_CBEFF_read(TC_bytes encoded, TC_PIV_CBEFF* out)
{
  return tc_piv_cbeff_read(encoded, out);
}
#endif
#endif

#if TC_PIV_NEEDS_CBEFF_METADATA
#include "x509_time_internal.h"

static int cbeff_time(const uint8_t* bytes, TC_X509_time* out)
{
  if (bytes[0] > 99 || bytes[1] > 99 || bytes[7] != 'Z')
    return 0;
  *out = (TC_X509_time){
      (unsigned)bytes[0] * 100 + bytes[1], bytes[2], bytes[3], bytes[4], bytes[5], bytes[6]};
  return 1;
}

TC_TLV_result tc_piv_cbeff_metadata_read(TC_bytes encoded, TC_PIV_CBEFF_metadata* out)
{
  enum {
    SECURITY_OFFSET = 1,
    SIGNED_PLAIN = 0x0d,
    SIGNED_ENCRYPTED = 0x0f,
    FORMAT_OWNER_OFFSET = 8,
    FORMAT_TYPE_OFFSET = 10,
    CREATED_OFFSET = 12,
    VALID_FROM_OFFSET = 20,
    VALID_UNTIL_OFFSET = 28,
    BIOMETRIC_TYPE_OFFSET = 36,
    DATA_TYPE_OFFSET = 39,
    QUALITY_OFFSET = 40,
    CREATOR_OFFSET = 41,
    CREATOR_BYTES = 18,
    RESERVED_OFFSET = 84,
    RESERVED_BYTES = 4
  };
  TC_PIV_CBEFF container;
  TC_PIV_CBEFF_metadata parsed = {0};
  TC_bytes input, output;
  int order;
  if (!out || tc_pki_storage_span(encoded.data, encoded.length, 1, &input) != TC_TLV_OK ||
      tc_pki_storage_span(out, 1, sizeof *out, &output) != TC_TLV_OK ||
      !tc_internal_ranges_disjoint(input.data, input.length, output.data, output.length))
    return TC_TLV_ARGUMENT;
  TC_TLV_result result = tc_piv_cbeff_read(encoded, &container);
  if (result != TC_TLV_OK)
    return result;
  const uint8_t* bytes = container.signed_content.data;
  if (bytes[SECURITY_OFFSET] != SIGNED_PLAIN && bytes[SECURITY_OFFSET] != SIGNED_ENCRYPTED)
    return TC_TLV_INVALID;
  parsed.encrypted = bytes[SECURITY_OFFSET] == SIGNED_ENCRYPTED;
  if (!cbeff_time(bytes + CREATED_OFFSET, &parsed.created) ||
      !cbeff_time(bytes + VALID_FROM_OFFSET, &parsed.valid_from) ||
      !cbeff_time(bytes + VALID_UNTIL_OFFSET, &parsed.valid_until) ||
      tc_x509_time_compare(&parsed.created, &parsed.valid_from, &order) != TC_TLV_OK || order > 0 ||
      tc_x509_time_compare(&parsed.valid_from, &parsed.valid_until, &order) != TC_TLV_OK ||
      order > 0)
    return TC_TLV_INVALID;
  parsed.quality =
      bytes[QUALITY_OFFSET] < 128 ? bytes[QUALITY_OFFSET] : (int)bytes[QUALITY_OFFSET] - 256;
  if (parsed.quality < -2 || parsed.quality > 100)
    return TC_TLV_INVALID;
  size_t creator_bytes = 0;
  while (creator_bytes < CREATOR_BYTES && bytes[CREATOR_OFFSET + creator_bytes]) {
    const uint8_t value = bytes[CREATOR_OFFSET + creator_bytes];
    if (value < 0x20 || value > 0x7e)
      return TC_TLV_INVALID;
    ++creator_bytes;
  }
  if (creator_bytes == CREATOR_BYTES)
    return TC_TLV_INVALID;
  parsed.creator = (TC_bytes){bytes + CREATOR_OFFSET, creator_bytes};
  for (size_t i = 0; i < RESERVED_BYTES; ++i)
    if (bytes[RESERVED_OFFSET + i])
      return TC_TLV_INVALID;
  parsed.format_owner = tc_internal_load_be16(bytes + FORMAT_OWNER_OFFSET);
  parsed.format_type = tc_internal_load_be16(bytes + FORMAT_TYPE_OFFSET);
  parsed.biometric_type = ((uint32_t)bytes[BIOMETRIC_TYPE_OFFSET] << 16) |
                          ((uint32_t)bytes[BIOMETRIC_TYPE_OFFSET + 1] << 8) |
                          bytes[BIOMETRIC_TYPE_OFFSET + 2];
  parsed.data_type = bytes[DATA_TYPE_OFFSET];
  *out = parsed;
  return TC_TLV_OK;
}

#if TC_PIV_ENABLE_CBEFF_METADATA
TC_TLV_result TC_PIV_CBEFF_metadata_read(TC_bytes encoded, TC_PIV_CBEFF_metadata* out)
{
  return tc_piv_cbeff_metadata_read(encoded, out);
}
#endif
#endif

#if TC_PIV_NEEDS_CBEFF_FORMAT
TC_PIV_CBEFF_format tc_piv_cbeff_format_identify(const TC_PIV_CBEFF_metadata* metadata)
{
  enum {
    OWNER_INCITS = 0x001b,
    OWNER_ISO = 0x0101,
    FORMAT_FINGERPRINT_IMAGE = 0x0401,
    FORMAT_FINGERPRINT_TEMPLATE = 0x0201,
    FORMAT_IRIS_IMAGE = 0x0009,
    FORMAT_FACE_IMAGE = 0x0501,
    TYPE_FINGERPRINT = 0x000008,
    TYPE_IRIS = 0x000010,
    TYPE_FACE = 0x000002,
    PROCESSING_MASK = 0xe0,
    RAW = 0x20,
    PROCESSED = 0x80,
    INTERMEDIATE = 0x40
  };
  static const struct {
    uint16_t owner, type;
    uint8_t biometric, processing;
    TC_PIV_CBEFF_format format;
  } formats[] = {{OWNER_INCITS, FORMAT_FINGERPRINT_IMAGE, TYPE_FINGERPRINT, RAW,
                  TC_PIV_CBEFF_FINGERPRINT_IMAGE},
                 {OWNER_INCITS, FORMAT_FINGERPRINT_TEMPLATE, TYPE_FINGERPRINT, PROCESSED,
                  TC_PIV_CBEFF_FINGERPRINT_TEMPLATE},
                 {OWNER_ISO, FORMAT_IRIS_IMAGE, TYPE_IRIS, INTERMEDIATE, TC_PIV_CBEFF_IRIS_IMAGE},
                 {OWNER_INCITS, FORMAT_FACE_IMAGE, TYPE_FACE, RAW, TC_PIV_CBEFF_FACE_IMAGE}};
  if (!metadata)
    return TC_PIV_CBEFF_FORMAT_UNKNOWN;
  for (size_t i = 0; i < sizeof formats / sizeof *formats; ++i)
    if (metadata->format_owner == formats[i].owner && metadata->format_type == formats[i].type &&
        metadata->biometric_type == formats[i].biometric &&
        (metadata->data_type & PROCESSING_MASK) == formats[i].processing)
      return formats[i].format;
  return TC_PIV_CBEFF_FORMAT_UNKNOWN;
}

#if TC_PIV_ENABLE_CBEFF_FORMAT
TC_PIV_CBEFF_format TC_PIV_CBEFF_format_identify(const TC_PIV_CBEFF_metadata* metadata)
{
  return tc_piv_cbeff_format_identify(metadata);
}
#endif
#endif
