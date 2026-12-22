/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include <tiny_crypto/piv_certificate.h>
#include "tlv_internal.h"
#if TC_PIV_NEEDS_CERTIFICATE_READ
#include "internal.h"
#include "pki_internal.h"
#include "piv_certificate_internal.h"
#include "piv_container_internal.h"

#define HAS_SLOT (TC_PIV_ENABLE_CERTIFICATE_SLOT || TC_ENABLE_PIV_CARD_CHECK)
#define HAS_SM_SIGNER (TC_PIV_ENABLE_CERTIFICATE_SM_SIGNER || TC_ENABLE_PIV_CARD_CHECK)
#define HAS_TWIC (TC_PIV_ENABLE_CERTIFICATE_TWIC || (TC_ENABLE_PIV_CARD_CHECK && TC_ENABLE_TWIC))

enum {
  CERTIFICATE_TAG = 0x70,
  CERTINFO_TAG = 0x71,
  MSCUID_TAG = 0x72,
  INTERMEDIATE_TAG = 0x7f21,
  ERROR_DETECTION_TAG = 0xfe,
  MSCUID_MAX = 38,
  INTERMEDIATE_MAX = 601
};
static const TC_TLV_limits limits = {SIZE_MAX, SIZE_MAX, 4, 1};

const tc_piv_certificate_rules* tc_piv_certificate_rules_get(TC_PIV_certificate_profile profile)
{
  /* SP 800-73-5 Part 1 Table 43 adds the intermediate CVC to the SM signer
   * container. SP 800-73-4 Part 1 Tables 10, 15-17 and 20-39 and SP 800-73-5
   * Part 1 Tables 21-40 allow a historic MSCUID in the key slots. */
#if HAS_SLOT
  static const tc_piv_certificate_rules slot = {0, 1, 0};
  if (profile == TC_PIV_CERTIFICATE_SLOT)
    return &slot;
#endif
#if HAS_SM_SIGNER
  static const tc_piv_certificate_rules sm_signer = {1, 0, 0};
  if (profile == TC_PIV_CERTIFICATE_SM_SIGNER)
    return &sm_signer;
#endif
#if HAS_TWIC
  /* TWIC Part 2 v5 section 4.7.1 lists 70 and 71. NEXGEN cards also carry FE. */
  static const tc_piv_certificate_rules twic = {0, 0, 1};
  if (profile == TC_PIV_CERTIFICATE_TWIC)
    return &twic;
#endif
  return NULL;
}

static TC_TLV_result read_container(TC_bytes input, const tc_piv_certificate_rules* rules,
                                    size_t max_certificate_bytes, TC_PIV_certificate* out)
{
  TC_TLV_element element;
  TC_TLV_reader reader;
  TC_bytes contents;
  TC_TLV_result result = tc_piv_container_contents(input, &limits, &contents);
  if (result != TC_TLV_OK)
    return result;
  result = tc_tlv_reader_init(&reader, contents, TC_TLV_ISO7816, &limits);
  if (result != TC_TLV_OK)
    return result;
  result = tc_pki_next(&reader, CERTIFICATE_TAG, &element);
  if (result != TC_TLV_OK)
    return result;
  if (!element.value.length)
    return TC_TLV_INVALID;
  /* SP 800-73-5 Part 1 Tables 11, 16-18 and 21-40 footnotes make 1856 bytes a
   * recommended size, so the caller sets the bound. */
  if (element.value.length > max_certificate_bytes)
    return TC_TLV_LIMIT;
  out->certificate = element.value;
  result = tc_pki_next(&reader, CERTINFO_TAG, &element);
  if (result != TC_TLV_OK)
    return result;
  if (element.value.length != 1 || element.value.data[0] > 1)
    return TC_TLV_INVALID;
  out->compression = element.value.data[0] ? TC_PIV_CERTIFICATE_GZIP : TC_PIV_CERTIFICATE_PLAIN;
  if (rules->end_optional && tc_pki_end(&reader))
    return TC_TLV_OK;
  result = tc_tlv_next(&reader, &element);
  if (result != TC_TLV_OK)
    return result;
#if HAS_SM_SIGNER
  if (rules->intermediate_cvc && tc_tlv_tag_is(&element, INTERMEDIATE_TAG)) {
    if (!element.value.length)
      return TC_TLV_INVALID;
    if (element.value.length > INTERMEDIATE_MAX)
      return TC_TLV_LIMIT;
    out->intermediate_cvc = element.encoded;
    result = tc_tlv_next(&reader, &element);
    if (result != TC_TLV_OK)
      return result;
  }
#endif
  /* The MSCUID holds at most 38 bytes. */
#if HAS_SLOT
  if (rules->mscuid && tc_tlv_tag_is(&element, MSCUID_TAG)) {
    if (!element.value.length || element.value.length > MSCUID_MAX)
      return TC_TLV_INVALID;
    out->mscuid = element.value;
    result = tc_tlv_next(&reader, &element);
    if (result != TC_TLV_OK)
      return result;
  }
#endif
  return tc_tlv_tag_is(&element, ERROR_DETECTION_TAG) && !element.value.length &&
                 tc_pki_end(&reader)
             ? TC_TLV_OK
             : TC_TLV_INVALID;
}

TC_TLV_result tc_piv_certificate_read(TC_bytes input, TC_PIV_certificate_profile profile,
                                      size_t max_certificate_bytes, TC_PIV_certificate* out)
{
  TC_PIV_certificate decoded = {{NULL, 0}, {NULL, 0}, {NULL, 0}, TC_PIV_CERTIFICATE_PLAIN};
  const tc_piv_certificate_rules* rules = tc_piv_certificate_rules_get(profile);
  if (!out || (!input.data && input.length) || !max_certificate_bytes || !rules ||
      !tc_internal_ranges_disjoint(input.data, input.length, out, sizeof *out))
    return TC_TLV_ARGUMENT;
  TC_TLV_result result = read_container(input, rules, max_certificate_bytes, &decoded);
  if (result == TC_TLV_OK)
    *out = decoded;
  return result == TC_TLV_MORE || result == TC_TLV_END ? TC_TLV_INVALID : result;
}

#if TC_PIV_ENABLE_CERTIFICATE_READ
TC_TLV_result TC_PIV_certificate_read(TC_bytes input, TC_PIV_certificate_profile profile,
                                      size_t max_certificate_bytes, TC_PIV_certificate* out)
{
  return tc_piv_certificate_read(input, profile, max_certificate_bytes, out);
}
#endif
#endif
