/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include <tiny_crypto/twic_tpk.h>
#include "tlv_internal.h"
#include <tiny_crypto/common.h>
#if TC_ENABLE_TWIC_TPK &&                                                                          \
    (TC_FORMAT_SELECTED(TWIC_TPK_CARD) || TC_FORMAT_SELECTED(TWIC_TPK_BARCODE) ||                  \
     TC_FORMAT_SELECTED(TWIC_TPK_CONTENTS))
#include "credential_text_internal.h"
#include "internal.h"
#include <string.h>

enum { CONTAINER_BYTES = 44, FIELD_COUNT = 3, AES128_ECB = 8 };

static TC_TLV_result fields_read(TC_bytes input, TC_TWIC_tpk* out)
{
  const TC_TLV_limits limits = {CONTAINER_BYTES, CONTAINER_BYTES, FIELD_COUNT, 1};
  TC_TLV_element fields[FIELD_COUNT];
  TC_TLV_reader reader;
  TC_TLV_result result = tc_tlv_reader_init(&reader, input, TC_TLV_ISO7816, &limits);
  if (result != TC_TLV_OK)
    return result;
  for (size_t i = 0; i < FIELD_COUNT; ++i) {
    result = tc_tlv_next(&reader, &fields[i]);
    if (result != TC_TLV_OK)
      return result == TC_TLV_END || result == TC_TLV_MORE ? TC_TLV_INVALID : result;
    if (fields[i].encoded.data[0] != 0xc0 + i)
      return TC_TLV_INVALID;
  }
  if (reader.offset != reader.input.length)
    return TC_TLV_INVALID;
  if (fields[1].value.length != 1 || fields[2].value.length != 1 || fields[2].value.data[0])
    return TC_TLV_INVALID;
  if (fields[1].value.data[0] != AES128_ECB || fields[0].value.length != TC_TWIC_TPK_BYTES)
    return TC_TLV_UNSUPPORTED;
  memcpy(out->key, fields[0].value.data, TC_TWIC_TPK_BYTES);
  return TC_TLV_OK;
}

#if TC_FORMAT_SELECTED(TWIC_TPK_CARD) || TC_FORMAT_SELECTED(TWIC_TPK_BARCODE)
static TC_TLV_result container_read(TC_bytes input, TC_TWIC_tpk* out)
{
  static const uint8_t tag[] = {0xdf, 0xc1, 1};
  const TC_TLV_limits limits = {CONTAINER_BYTES, CONTAINER_BYTES, FIELD_COUNT, 1};
  TC_TLV_element container;
  if (input.length < sizeof tag || memcmp(input.data, tag, sizeof tag))
    return TC_TLV_INVALID;
  TC_TLV_result result = tc_tlv_read_definite(input, TC_TLV_ISO7816, &limits, &container);
  if (result != TC_TLV_OK)
    return result == TC_TLV_MORE ? TC_TLV_INVALID : result;
  if (container.encoded.length != input.length)
    return TC_TLV_INVALID;
  return fields_read(container.value, out);
}
#endif

#if TC_FORMAT_SELECTED(TWIC_TPK_BARCODE)
static TC_TLV_result barcode_read(TC_bytes input, TC_TWIC_tpk* out)
{
  if (input.length % 2 || input.length > CONTAINER_BYTES * 2)
    return TC_TLV_INVALID;
  uint8_t decoded[CONTAINER_BYTES] = {0};
  TC_TLV_result result = TC_TLV_INVALID;
  const size_t length = input.length / 2;
  if (!tc_credential_hex_decode(input.data, length, decoded))
    goto cleanup;
  /* The printed barcode example transposes the card-container prefix. */
  if (length >= 3 && decoded[0] == 0xdc && decoded[1] == 0xf1 && decoded[2] == 1) {
    decoded[0] = 0xdf;
    decoded[1] = 0xc1;
  }
  result = container_read((TC_bytes){decoded, length}, out);
cleanup:
  TC_secure_zero(decoded, sizeof decoded);
  return result;
}
#endif

TC_TLV_result TC_TWIC_tpk_read(TC_bytes input, TC_TWIC_tpk_encoding encoding, TC_TWIC_tpk* out)
{
  if (!out || (input.length && !input.data) ||
      !tc_internal_ranges_disjoint(input.data, input.length, out, sizeof *out) ||
      (encoding != TC_TWIC_TPK_CARD && encoding != TC_TWIC_TPK_BARCODE_HEX &&
       encoding != TC_TWIC_TPK_CONTENTS))
    return TC_TLV_ARGUMENT;
  switch (encoding) {
#if TC_FORMAT_SELECTED(TWIC_TPK_CONTENTS)
  case TC_TWIC_TPK_CONTENTS:
    return fields_read(input, out);
#endif
#if TC_FORMAT_SELECTED(TWIC_TPK_CARD)
  case TC_TWIC_TPK_CARD:
    return container_read(input, out);
#endif
#if TC_FORMAT_SELECTED(TWIC_TPK_BARCODE)
  case TC_TWIC_TPK_BARCODE_HEX:
    return barcode_read(input, out);
#endif
  default:
    return TC_TLV_UNSUPPORTED;
  }
}
#endif
