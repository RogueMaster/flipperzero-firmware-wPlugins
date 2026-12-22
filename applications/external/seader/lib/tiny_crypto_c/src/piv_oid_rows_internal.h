/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_PIV_OID_ROWS_INTERNAL_H
#define TC_PIV_OID_ROWS_INTERNAL_H
#include <tiny_crypto/piv_oid.h>
#include <string.h>

typedef struct {
  uint8_t id;
  uint8_t length;
  uint8_t suffix[4];
} oid_row;

/* TWIC Part 2 v5/v11 section 6. Only these suffixes are shared.
 * CITE replaces Federal policy values and leaves the TWIC arc unchanged. */
#define TC_OID_FASCN_ROW {TC_PIV_OID_FASCN, 2, {6, 6}}
#define TC_OID_CARD_AUTH_ROW {TC_PIV_OID_CARD_AUTHENTICATION, 2, {6, 8}}
#define TC_OID_SIGNING_ROW {TC_PIV_OID_CONTENT_SIGNING, 2, {6, 7}}
#define TC_OID_BACKGROUND_ROW {TC_PIV_OID_BACKGROUND_CHECK, 3, {6, 9, 1}}
#define TC_OID_PRODUCTION_POLICY(production, cite) 2, 1, 3, production
/* clang-format off */
#define TC_OID_COMMON_ROW(policy)      {TC_PIV_OID_POLICY_COMMON, 4, {policy(6, 8)}}
#define TC_OID_DEVICES_ROW(policy)     {TC_PIV_OID_POLICY_DEVICES, 4, {policy(8, 10)}}
#define TC_OID_AUTH_ROW(policy)        {TC_PIV_OID_POLICY_AUTHENTICATION, 4, {policy(13, 11)}}
#define TC_OID_CARD_POLICY_ROW(policy) {TC_PIV_OID_POLICY_CARD_AUTHENTICATION, 4, {policy(17, 13)}}
/* clang-format on */

static inline TC_PIV_oid tc_piv_match_rows(const uint8_t* suffix, size_t suffix_len,
                                           const oid_row* rows, size_t count)
{
  for (size_t i = 0; i < count; ++i)
    if (suffix_len == rows[i].length && !memcmp(suffix, rows[i].suffix, suffix_len))
      return (TC_PIV_oid)rows[i].id;
  return TC_PIV_OID_UNKNOWN;
}

#endif
