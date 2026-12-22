/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_PIV_DISCOVERY_INTERNAL_H_
#define TC_PIV_DISCOVERY_INTERNAL_H_
#include <tiny_crypto/piv_discovery.h>

#if TC_PIV_NEEDS_DISCOVERY_READ
static inline int tc_piv_discovery_profile_known(TC_PIV_discovery_profile profile)
{
  return (TC_PIV_NEEDS_DISCOVERY_PIV && profile == TC_PIV_DISCOVERY_PIV) ||
         (TC_PIV_NEEDS_DISCOVERY_TWIC && profile == TC_PIV_DISCOVERY_TWIC);
}
#endif

#if TC_ENABLE_PIV_VCI || TC_ENABLE_PIV_CARD_CHECK
TC_TLV_result tc_piv_discovery_read(TC_bytes encoded, TC_PIV_discovery_profile profile,
                                    TC_PIV_discovery* out);
#endif
#endif
