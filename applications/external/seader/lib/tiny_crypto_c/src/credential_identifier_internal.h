/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_CREDENTIAL_IDENTIFIER_INTERNAL_H_
#define TC_CREDENTIAL_IDENTIFIER_INTERNAL_H_

#include <tiny_crypto/twic_uuid.h>

#define TC_FASCN_NEEDS_READ (TC_FORMAT_SELECTED(FASCN_READ) || TC_PIV_NEEDS_CARD_IDENTIFIERS)
#define TC_TWIC_UUID_NEEDS_MATCH                                                                   \
  (TC_FORMAT_SELECTED(TWIC_UUID_MATCH) || TC_PIV_NEEDS_TWIC_IDENTIFIERS)
#define TC_TWIC_UUID_NEEDS_READ (TC_FORMAT_SELECTED(TWIC_UUID_READ) || TC_TWIC_UUID_NEEDS_MATCH)

/* Shared identifier checks for typed credential readers. */
TC_TLV_result tc_fascn_read(TC_bytes encoded, TC_FASCN* out);
TC_TLV_result tc_twic_uuid_read(TC_bytes encoded, uint64_t* number);
TC_TLV_result tc_twic_uuid_match(TC_bytes encoded, const TC_FASCN* fascn, int* matched);

#endif
