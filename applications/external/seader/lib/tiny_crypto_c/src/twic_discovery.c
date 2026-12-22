/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* TWIC Discovery Object PIN policies. */
#include <tiny_crypto/piv_discovery.h>
#if TC_PIV_NEEDS_DISCOVERY_TWIC
#include "twic_card_objects_internal.h"
#include "twic_aid_internal.h"
#include <string.h>

int tc_twic_discovery_accept(TC_bytes aid, uint8_t policy, uint8_t preference)
{
  if (preference)
    return 0;
  /* TWIC Part 2 sections 4.2 and 4.7.5 describe two PIV application
   * encodings. The TWIC application has no PIN and uses 00 00. */
  if (aid.length == TC_PIV_AID_BYTES && !memcmp(aid.data, tc_piv_aid, TC_PIV_AID_BYTES))
    return policy == TC_PIV_POLICY_PIV_PIN || policy == 0x04;
  return policy == 0 && tc_twic_aid_known(aid);
}
#endif
