/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_PIV_CMS_INTERNAL_H_
#define TC_PIV_CMS_INTERNAL_H_
#include <tiny_crypto/piv_card.h>
#include <tiny_crypto/piv_cms.h>

#if TC_PIV_NEEDS_CMS
/* Additional signed-object restrictions for TWIC. Other profiles use the
 * caller's CMS and hash selection policy. */
int tc_piv_digest_allowed(TC_PIV_card_profile profile, TC_hash_algorithm hash);
int tc_piv_digest_oid_allowed(TC_PIV_card_profile profile, TC_bytes oid);
#endif
#endif
