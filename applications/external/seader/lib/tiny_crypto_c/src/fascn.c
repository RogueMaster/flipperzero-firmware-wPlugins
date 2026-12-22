/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include <tiny_crypto/fascn.h>
#include "credential_identifier_internal.h"
#if TC_ENABLE_FASCN && (TC_FASCN_NEEDS_READ || TC_FORMAT_SELECTED(FASCN_WRITE))
#include "internal.h"
#include <string.h>

enum {
  CHARACTER_BITS = 5,
  CHARACTERS = 40,
  FIELDS = 10,
  START = 0x0b,
  SEPARATOR = 0x0d,
  END = 0x0f,
  END_POSITION = 38,
  LRC_POSITION = 39
};
/* The 10-digit person identifier is split into two 5-digit uint32_t halves so
 * encoding and decoding need no 64-bit division on constrained targets. */
static const struct {
  uint8_t first, digits;
  uint32_t limit;
} fields[FIELDS] = {{1, 4, 10000u},  {6, 4, 10000u},   {11, 6, 1000000u}, {18, 1, 10u},
                    {20, 1, 10u},    {22, 5, 100000u}, {27, 5, 100000u},  {32, 1, 10u},
                    {33, 4, 10000u}, {37, 1, 10u}};

#if TC_FASCN_NEEDS_READ
static unsigned character(const uint8_t* encoded, size_t index, unsigned* parity)
{
  unsigned value = 0, odd = 0;
  for (unsigned bit = 0; bit < CHARACTER_BITS; ++bit) {
    const size_t position = index * CHARACTER_BITS + bit;
    const unsigned set = (encoded[position / 8] >> (7 - position % 8)) & 1u;
    odd ^= set;
    if (bit < CHARACTER_BITS - 1)
      value |= set << bit;
  }
  *parity = odd;
  return value;
}
#endif

#if TC_FORMAT_SELECTED(FASCN_WRITE)
static void put_character(uint8_t* encoded, size_t index, unsigned value)
{
  unsigned parity = 1;
  for (unsigned bit = 0; bit < CHARACTER_BITS; ++bit) {
    const size_t position = index * CHARACTER_BITS + bit;
    const unsigned set = bit < CHARACTER_BITS - 1 ? (value >> bit) & 1u : parity;
    parity ^= set;
    encoded[position / 8] |= (uint8_t)(set << (7 - position % 8));
  }
}
#endif

static unsigned delimiter(size_t position)
{
  if (!position)
    return START;
  if (position == END_POSITION)
    return END;
  return SEPARATOR;
}

#if TC_FASCN_NEEDS_READ
TC_TLV_result tc_fascn_read(TC_bytes encoded, TC_FASCN* out)
{
  uint32_t values[FIELDS] = {0};
  unsigned checksum = 0;
  size_t field = 0;
  if (!out || (!encoded.data && encoded.length) ||
      !tc_internal_ranges_disjoint(encoded.data, encoded.length, out, sizeof *out))
    return TC_TLV_ARGUMENT;
  if (encoded.length != TC_FASCN_BYTES)
    return TC_TLV_INVALID;
  for (size_t i = 0; i < CHARACTERS; ++i) {
    unsigned parity;
    const unsigned value = character(encoded.data, i, &parity);
    if (!parity)
      return TC_TLV_INVALID;
    checksum ^= value;
    if (i == LRC_POSITION)
      break;
    while (field < FIELDS && i >= (size_t)fields[field].first + fields[field].digits)
      ++field;
    if (field < FIELDS && i >= fields[field].first) {
      if (value > 9)
        return TC_TLV_INVALID;
      values[field] = values[field] * 10u + value;
    } else if (value != delimiter(i))
      return TC_TLV_INVALID;
  }
  if (checksum)
    return TC_TLV_INVALID;
  const uint64_t person = (uint64_t)values[5] * UINT64_C(100000) + values[6];
  const TC_FASCN parsed = {person,
                           values[2],
                           (uint16_t)values[0],
                           (uint16_t)values[1],
                           (uint16_t)values[8],
                           (uint8_t)values[3],
                           (uint8_t)values[4],
                           (uint8_t)values[7],
                           (uint8_t)values[9]};
  *out = parsed;
  return TC_TLV_OK;
}
#endif

#if TC_FORMAT_SELECTED(FASCN_WRITE)
TC_TLV_result TC_FASCN_write(const TC_FASCN* value, TC_buffer out)
{
  if (!value || (!out.data && out.capacity) ||
      !tc_internal_ranges_disjoint(value, sizeof *value, out.data, out.capacity))
    return TC_TLV_ARGUMENT;
  if (value->person >= UINT64_C(10000000000))
    return TC_TLV_ARGUMENT;
  /* Split 34-bit person (< 10^10) by 100000 using 32-bit arithmetic:
   * 2^32 = 42949 * 100000 + 67296. */
  const uint32_t person_top = (uint32_t)(value->person >> 32);
  const uint32_t person_bot = (uint32_t)value->person;
  const uint32_t rem = (person_bot % 100000u) + person_top * 67296u;
  const uint32_t person_lo = rem % 100000u;
  const uint32_t person_hi = (person_bot / 100000u) + person_top * 42949u + (rem / 100000u);
  uint32_t values[FIELDS] = {
      value->agency, value->system, value->credential, value->series,       value->issue,
      person_hi,     person_lo,     value->category,   value->organization, value->association};
  /* PACS TIG v2.3 section 6.1: each field has a fixed decimal width. A wider
   * caller value is an argument error, checked before the capacity. */
  for (size_t i = 0; i < FIELDS; ++i) {
    if (values[i] >= fields[i].limit)
      return TC_TLV_ARGUMENT;
  }
  if (out.capacity < TC_FASCN_BYTES)
    return TC_TLV_LIMIT;
  /* All validation precedes output writes. Each character occupies five bits. */
  memset(out.data, 0, TC_FASCN_BYTES);
  unsigned checksum = 0;
  size_t field = 0;
  for (size_t i = 0; i < LRC_POSITION; ++i) {
    while (field < FIELDS && i >= (size_t)fields[field].first + fields[field].digits)
      ++field;
    if (field < FIELDS && i >= fields[field].first)
      continue;
    const unsigned control = delimiter(i);
    put_character(out.data, i, control);
    checksum ^= control;
  }
  for (size_t i = 0; i < FIELDS; ++i) {
    for (size_t j = fields[i].digits; j; --j) {
      const unsigned digit = (unsigned)(values[i] % 10u);
      values[i] /= 10u;
      put_character(out.data, fields[i].first + j - 1, digit);
      checksum ^= digit;
    }
  }
  put_character(out.data, LRC_POSITION, checksum);
  return TC_TLV_OK;
}
#endif

#if TC_FORMAT_SELECTED(FASCN_READ)
TC_TLV_result TC_FASCN_read(TC_bytes encoded, TC_FASCN* out)
{
  return tc_fascn_read(encoded, out);
}
#endif
#endif
