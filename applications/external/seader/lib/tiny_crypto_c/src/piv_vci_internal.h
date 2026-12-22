/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_PIV_VCI_INTERNAL_H_
#define TC_PIV_VCI_INTERNAL_H_
#include <tiny_crypto/piv_vci.h>
#include "piv_link_internal.h"

#if TC_ENABLE_PIV_VCI && TC_APDU_ENABLE_CHANNEL
/* Hold each exchange descriptor and response storage until finish.
 * Abort the APDU exchange before finishing a failed transport. */
typedef struct {
  tc_piv_wire_command wire;
  uint8_t command[TC_PIV_GET_DATA_COMMAND_BYTES];
  uint8_t secured;
} tc_piv_discovery_exchange;

TC_PIV_result tc_piv_discovery_begin(TC_PIV_link* link, TC_PIV_discovery_profile profile,
                                     TC_buffer response, TC_PIV_discovery* out,
                                     tc_piv_discovery_exchange* state, TC_APDU_exchange* exchange,
                                     TC_APDU_transmission* send);
TC_PIV_result tc_piv_discovery_finish(TC_PIV_link* link, TC_PIV_discovery_profile profile,
                                      TC_buffer response, TC_PIV_discovery* out,
                                      const tc_piv_discovery_exchange* state, TC_APDU_result result,
                                      const TC_APDU_response* answer);

typedef struct {
  tc_piv_wire_command wire;
  uint8_t response[TC_PIV_VERIFY_ANSWER_BYTES];
} tc_piv_pairing_exchange;

/* Open immediately if pairing is waived. Otherwise request one exchange. */
TC_PIV_result tc_piv_vci_prepare(TC_PIV_link* link, const TC_PIV_discovery* discovery,
                                 TC_bytes pairing_code, TC_PIV_vci_mode* out,
                                 uint8_t* needs_pairing);
TC_PIV_result tc_piv_pairing_begin(TC_PIV_link* link, TC_bytes pairing_code,
                                   tc_piv_pairing_exchange* state, TC_APDU_exchange* exchange,
                                   TC_APDU_transmission* send);
TC_PIV_result tc_piv_pairing_finish(TC_PIV_link* link, TC_PIV_vci_mode* out,
                                    tc_piv_pairing_exchange* state, TC_APDU_result result,
                                    const TC_APDU_response* answer);
#endif
#endif
