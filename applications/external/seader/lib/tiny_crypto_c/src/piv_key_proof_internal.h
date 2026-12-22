/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* The key policy check and profile rules shared by the key policy and the
 * key proof. */
#ifndef TC_PIV_KEY_PROOF_INTERNAL_H_
#define TC_PIV_KEY_PROOF_INTERNAL_H_
#include <tiny_crypto/piv_key_proof.h>

#if TC_PIV_NEEDS_KEY_PROOF
#include "piv_link_internal.h"

typedef struct {
  const TC_X509_signature_provider* provider;
  TC_PIV_key_proof_workspace* workspace;
  TC_work_budget* work;
} tc_piv_key_proof_call;

#if TC_APDU_ENABLE_CHANNEL
/* Keep the proof inputs, wire descriptor and call storage live until finish.
 * Abort the exchange before finishing an uncertain transport failure. */
#if TC_ENABLE_PIV_KEY_PROOF
TC_PIV_result tc_piv_key_proof_begin(TC_PIV_link* link, const TC_PIV_key_proof_request* request,
                                     TC_random_source random, const tc_piv_key_proof_call* call,
                                     tc_piv_wire_command* wire, TC_APDU_exchange* exchange,
                                     TC_APDU_transmission* send);
#endif
#if TC_ENABLE_TWIC_NEXGEN_KEY_PROOF
TC_PIV_result tc_twic_nexgen_key_proof_begin(TC_PIV_link* link,
                                             const TC_TWIC_nexgen_proof_request* request,
                                             TC_random_source random,
                                             const tc_piv_key_proof_call* call,
                                             tc_piv_wire_command* wire, TC_APDU_exchange* exchange,
                                             TC_APDU_transmission* send);
#endif
TC_PIV_result tc_piv_key_proof_finish(TC_PIV_link* link, const TC_X509_certificate* certificate,
                                      const tc_piv_key_proof_call* call,
                                      const tc_piv_wire_command* wire, TC_APDU_result result,
                                      const TC_APDU_response* answer);
#endif
/* Key rules of a card profile.
 * rsa1024             RSA-1024 (06) is accepted when the policy allows it.
 * rsa2048_sunset      SP 800-78-5 Table 10 ends RSA-2048 (07) after 2030.
 * algorithm_mask      0, or one bit per accepted PIV algorithm identifier. */
typedef struct {
  uint8_t rsa1024;
  uint8_t rsa2048_sunset;
  uint32_t algorithm_mask;
} tc_piv_key_profile_rules;

/* Rules of profile, or NULL for an unknown one. */
const tc_piv_key_profile_rules* tc_piv_key_profile_rules_get(TC_PIV_card_profile profile);

/* 1 when policy holds a known profile and padding, allow_rsa1024 of 0 or 1
 * and a valid time. */
int tc_piv_key_policy_valid(const TC_PIV_key_policy* policy);

TC_PIV_result tc_piv_key_parameters_select(const TC_X509_certificate* certificate,
                                           const TC_PIV_key_policy* policy, unsigned algorithms,
                                           TC_PIV_key_parameters* out);
#endif
#endif
