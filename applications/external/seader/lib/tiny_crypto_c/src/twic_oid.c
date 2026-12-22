/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * TWIC object identifiers from TWIC Part 2 v5 and v11 section 6. Entries
 * with a PIV counterpart use the same suffix beneath the TWIC root. */
#include "twic_oid_internal.h"
#if TC_CMS_NEEDS_TWIC_ATTRIBUTE_OIDS || TC_PIV_HAS_TWIC_SIGNER_OIDS
#include "piv_oid_rows_internal.h"

/* 1.3.6.1.4.1.29138 */
static const uint8_t twic_root[] = {0x2b, 6, 1, 4, 1, 0x81, 0xe3, 0x52};

static const oid_row twic_oids[] = {
    {TC_PIV_OID_POLICY_DIGITAL_SIGNATURE, 4, {2, 1, 3, 5}},
    TC_OID_COMMON_ROW(TC_OID_PRODUCTION_POLICY),
    TC_OID_DEVICES_ROW(TC_OID_PRODUCTION_POLICY),
    TC_OID_AUTH_ROW(TC_OID_PRODUCTION_POLICY),
    TC_OID_CARD_POLICY_ROW(TC_OID_PRODUCTION_POLICY),
    TC_OID_FASCN_ROW,
    TC_OID_SIGNING_ROW,
    TC_OID_CARD_AUTH_ROW,
    TC_OID_BACKGROUND_ROW,
};

TC_PIV_oid tc_twic_oid_identify(TC_bytes oid)
{
  if (oid.length <= sizeof twic_root || memcmp(oid.data, twic_root, sizeof twic_root))
    return TC_PIV_OID_UNKNOWN;
  return tc_piv_match_rows(oid.data + sizeof twic_root, oid.length - sizeof twic_root, twic_oids,
                           sizeof twic_oids / sizeof *twic_oids);
}
#endif
