/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* The secure messaging operations that TC_PIV_SM_key_request binds to a
 * link. Defined in piv_sm_apdu.c. */
#ifndef TC_PIV_SM_APDU_INTERNAL_H_
#define TC_PIV_SM_APDU_INTERNAL_H_
#include "piv_link_internal.h"

#include <tiny_crypto/piv_sm_apdu.h>

extern const struct tc_piv_link_security tc_piv_sm_security;

#if TC_ENABLE_PIV_SM_APDU
typedef struct {
  TC_PIV_SM* session;
  TC_PIV_SM_workspace* workspace;
  TC_PIV_SM_peer* peer;
  TC_buffer response;
  TC_PIV_SM_suite suite;
} tc_piv_sm_key_call;

#if TC_APDU_ENABLE_CHANNEL
/* Both descriptors stay live until finish, which publishes the peer or
 * clears the failed handshake. Abort the exchange first on transport loss. */
typedef struct {
  tc_piv_wire_command wire;
  uint8_t data[TC_PIV_SM_KEY_REQUEST_BYTES];
} tc_piv_sm_key_exchange;

TC_PIV_result tc_piv_sm_key_request_begin(TC_PIV_link* link, const tc_piv_sm_key_call* call,
                                          const uint8_t host_id[8], TC_random_source random,
                                          tc_piv_sm_key_exchange* state, TC_APDU_exchange* exchange,
                                          TC_APDU_transmission* send);
TC_PIV_result tc_piv_sm_key_request_finish(TC_PIV_link* link, const tc_piv_sm_key_call* call,
                                           const tc_piv_sm_key_exchange* state,
                                           TC_APDU_result result, const TC_APDU_response* answer);
#endif
#endif
#endif
