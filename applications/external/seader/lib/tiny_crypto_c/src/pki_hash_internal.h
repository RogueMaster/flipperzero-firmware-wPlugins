/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_PKI_HASH_INTERNAL_H_
#define TC_PKI_HASH_INTERNAL_H_
#include "hash_info_internal.h"
#include "pki_internal.h"

/* RFC 3370/5754 digest identifiers accept absent or NULL parameters.
 * Signature-algorithm parameters follow their own rules. */
static inline TC_TLV_result tc_pki_hash_parameters_profile(const TC_DER_algorithm* algorithm,
                                                           TC_TLV_profile profile)
{
  if (!algorithm || (algorithm->parameters.length && !algorithm->parameters.data))
    return TC_TLV_ARGUMENT;
  if (profile != TC_TLV_DER && profile != TC_TLV_BER)
    return TC_TLV_ARGUMENT;
  return !algorithm->parameters.length || tc_pki_null(algorithm->parameters, profile) == TC_TLV_OK
             ? TC_TLV_OK
             : TC_TLV_INVALID;
}

/* Resolve metadata independently of compiled hash implementations. Unknown
 * OIDs return UNSUPPORTED. Malformed OIDs and invalid parameters for known
 * algorithms return INVALID. Defined in pki_key.c. */
TC_TLV_result tc_pki_hash_algorithm_profile(const TC_DER_algorithm* algorithm,
                                            TC_TLV_profile profile, TC_hash_algorithm* out);
static inline TC_TLV_result tc_pki_hash_algorithm(const TC_DER_algorithm* algorithm,
                                                  TC_hash_algorithm* out)
{
  return tc_pki_hash_algorithm_profile(algorithm, TC_TLV_DER, out);
}
#endif
