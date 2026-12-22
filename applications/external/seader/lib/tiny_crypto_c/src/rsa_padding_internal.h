/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_RSA_PADDING_INTERNAL_H_
#define TC_RSA_PADDING_INTERNAL_H_
#include <tiny_crypto/rsa.h>
#include "hash_dispatch_internal.h"
#include "rsa_key_internal.h"

/* Hash scratch for one padding operation: a digest-sized block (64 bytes)
 * and a hash context. Both are wiped by the caller. */
typedef struct {
  uint8_t* block;
  TC_hash_context* context;
} tc_rsa_hash_scratch;

static inline uint32_t tc_rsa_hash_pairs_at_width(size_t modulus_bytes, uint32_t bits1024,
                                                  uint32_t bits2048, uint32_t bits3072,
                                                  uint32_t bits4096)
{
  switch (tc_rsa_modulus_mask(modulus_bytes)) {
  case 1u:
    return bits1024;
  case 2u:
    return bits2048;
  case 4u:
    return bits3072;
  case 8u:
    return bits4096;
  default:
    return 0;
  }
}

#define TC_RSA_HASH_PAIRS_AT(operation, bytes)                                                     \
  tc_rsa_hash_pairs_at_width(                                                                      \
      bytes, TC_RSA_HASH_PAIRS_FOR(operation, 1024, 1), TC_RSA_HASH_PAIRS_FOR(operation, 2048, 2), \
      TC_RSA_HASH_PAIRS_FOR(operation, 3072, 4), TC_RSA_HASH_PAIRS_FOR(operation, 4096, 8))

static inline int tc_rsa_hash_pair_enabled(uint32_t pairs, TC_hash_algorithm hash,
                                           TC_hash_algorithm mgf_hash)
{
  const unsigned digest = tc_hash_sha_index(hash), mask = tc_hash_sha_index(mgf_hash);
  if (digest == TC_HASH_SHA_FAMILY_COUNT || mask == TC_HASH_SHA_FAMILY_COUNT)
    return 0;
  const unsigned position = digest * TC_HASH_SHA_FAMILY_COUNT + mask;
  return (pairs & (UINT32_C(1) << position)) != 0;
}

static inline uint32_t tc_rsa_work_value(TC_RSA_result result, size_t cost)
{
  if (result != TC_RSA_OK)
    return 0;
#if SIZE_MAX > UINT32_MAX
  if (cost > UINT32_MAX)
    return 0;
#endif
  return (uint32_t)cost;
}

TC_RSA_result tc_rsa_mgf1_cost(TC_hash_algorithm hash, size_t seed_length, size_t length,
                               size_t* cost);
TC_RSA_result tc_rsa_mgf1_xor(TC_hash_algorithm hash, TC_bytes seed, uint8_t* output, size_t length,
                              uint8_t* block, TC_hash_context* workspace, uint32_t* work);
TC_RSA_result tc_rsa_pss_cost(size_t length, size_t bits, TC_hash_algorithm hash,
                              TC_hash_algorithm mgf_hash, size_t salt_length, size_t* cost);
TC_RSA_result tc_rsa_pss_encode(const TC_RSA_pss_options* options, TC_buffer output, size_t bits,
                                TC_bytes digest, TC_bytes salt, tc_rsa_hash_scratch hashes,
                                uint32_t* work);
TC_RSA_result tc_rsa_pss_check(const TC_RSA_pss_options* options, TC_buffer message, size_t bits,
                               TC_bytes digest, tc_rsa_hash_scratch hashes, uint32_t* work);
TC_RSA_result tc_rsa_oaep_parameters(size_t length, TC_hash_algorithm hash,
                                     TC_hash_algorithm mgf_hash, size_t label_length,
                                     tc_hash_info* info, size_t* cost);
TC_RSA_result tc_rsa_oaep_cost(size_t length, TC_hash_algorithm hash, TC_hash_algorithm mgf_hash,
                               size_t label_length, size_t* cost);
TC_RSA_result tc_rsa_oaep_prepare(size_t length, TC_hash_algorithm hash, TC_hash_algorithm mgf_hash,
                                  TC_bytes label, uint32_t* work, tc_hash_info* info);
TC_RSA_result tc_rsa_oaep_encode(const TC_RSA_oaep_options* options, TC_buffer output,
                                 TC_bytes message, TC_bytes seed, tc_rsa_hash_scratch hashes,
                                 uint32_t* work);
TC_RSA_result tc_rsa_oaep_decode(const TC_RSA_oaep_options* options, TC_buffer input,
                                 tc_rsa_hash_scratch hashes, uint32_t* work, TC_bytes* message);
#endif
