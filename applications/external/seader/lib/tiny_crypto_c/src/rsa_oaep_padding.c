/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * EME-OAEP padding and work sizing. */
#include <tiny_crypto/rsa.h>
#if TC_ENABLE_RSA && (TC_RSA_ENABLE_USE || TC_RSA_OAEP_MASK)
#define TC_MP_WORD_BITS TC_RSA_WORD_BITS
#include "rsa_internal.h"
#include "rsa_padding_internal.h"

uint32_t TC_RSA_oaep_work(const TC_RSA_oaep_options* options, size_t modulus_bytes)
{
  size_t cost = 0;
  if (!options || !tc_rsa_supported_modulus_size(modulus_bytes))
    return 0;
#if !TC_RSA_ENABLE_USE
  const uint32_t pairs = TC_RSA_HASH_PAIRS_AT(OAEP_ENCRYPT, modulus_bytes) |
                         TC_RSA_HASH_PAIRS_AT(OAEP_DECRYPT_FULL, modulus_bytes) |
                         TC_RSA_HASH_PAIRS_AT(OAEP_DECRYPT_CRT, modulus_bytes);
  if (!tc_rsa_hash_pair_enabled(pairs, options->hash, options->mgf_hash))
    return 0;
#endif
  const TC_RSA_result result = tc_rsa_oaep_cost(modulus_bytes, options->hash, options->mgf_hash,
                                                options->label.length, &cost);
  return tc_rsa_work_value(result, cost);
}

TC_RSA_result tc_rsa_oaep_parameters(size_t length, TC_hash_algorithm hash,
                                     TC_hash_algorithm mgf_hash, size_t label_length,
                                     tc_hash_info* info, size_t* cost)
{
  if (!tc_hash_info_get(hash, info) || !tc_hash_available(hash) || !tc_hash_available(mgf_hash))
    return TC_RSA_UNSUPPORTED;
  if (length < TC_RSA_OAEP_OVERHEAD(info->digest_length))
    return TC_RSA_INVALID;
  if (length == SIZE_MAX || label_length > SIZE_MAX - length - 1)
    return TC_RSA_LIMIT;
  *cost = length + label_length + 1;
  return TC_RSA_OK;
}

TC_RSA_result tc_rsa_oaep_cost(size_t length, TC_hash_algorithm hash, TC_hash_algorithm mgf_hash,
                               size_t label_length, size_t* cost)
{
  tc_hash_info info;
  size_t db_mask = 0, seed_mask = 0;
  TC_RSA_result result = tc_rsa_oaep_parameters(length, hash, mgf_hash, label_length, &info, cost);
  if (result != TC_RSA_OK)
    return result;
  const size_t h = info.digest_length, db_length = length - h - 1;
  result = tc_rsa_mgf1_cost(mgf_hash, h, db_length, &db_mask);
  if (result == TC_RSA_OK)
    result = tc_rsa_mgf1_cost(mgf_hash, db_length, h, &seed_mask);
  if (result != TC_RSA_OK)
    return result;
  if (db_mask > SIZE_MAX - *cost || seed_mask > SIZE_MAX - *cost - db_mask)
    return TC_RSA_LIMIT;
  *cost += db_mask + seed_mask;
  return TC_RSA_OK;
}

TC_RSA_result tc_rsa_oaep_prepare(size_t length, TC_hash_algorithm hash, TC_hash_algorithm mgf_hash,
                                  TC_bytes label, uint32_t* work, tc_hash_info* info)
{
  size_t cost;
  TC_RSA_result result = tc_rsa_oaep_parameters(length, hash, mgf_hash, label.length, info, &cost);
  if (result != TC_RSA_OK)
    return result;
  if (cost > *work)
    return TC_RSA_LIMIT;
  *work -= (uint32_t)cost; /* cost <= *work, checked above. */
  return TC_RSA_OK;
}

#if TC_RSA_ENABLE_USE || TC_RSA_OAEP_ENCRYPT_MASK
TC_RSA_result tc_rsa_oaep_encode(const TC_RSA_oaep_options* options, TC_buffer output,
                                 TC_bytes message, TC_bytes seed, tc_rsa_hash_scratch hashes,
                                 uint32_t* work)
{
  uint8_t* const encoded = output.data;
  const size_t length = output.capacity;
  const TC_bytes label = options->label;
  const TC_hash_algorithm hash = options->hash, mgf_hash = options->mgf_hash;
  uint8_t* const block = hashes.block;
  TC_hash_context* const workspace = hashes.context;
  tc_hash_info info;
  if (!encoded || (label.length && !label.data) || (message.length && !message.data) ||
      !seed.data || !block || !workspace || !work)
    return TC_RSA_ARGUMENT;
  TC_RSA_result result = tc_rsa_oaep_prepare(length, hash, mgf_hash, label, work, &info);
  if (result != TC_RSA_OK)
    return result;
  const size_t h = info.digest_length, db_length = length - h - 1;
  if (seed.length != h)
    return TC_RSA_ARGUMENT;
  const size_t max_message = length - TC_RSA_OAEP_OVERHEAD(h);
  if (message.length > max_message)
    return TC_RSA_INVALID;
  uint8_t* db = encoded + h + 1;
  if (tc_hash_digest_parts(hash, &label, 1, db, workspace) != TC_OK)
    return TC_RSA_ERROR;
  const size_t padding = max_message - message.length;
  memset(db + h, 0, padding);
  db[h + padding] = 1;
  if (message.length)
    memcpy(db + h + padding + 1, message.data, message.length);
  encoded[0] = 0;
  memcpy(encoded + 1, seed.data, h);
  result =
      tc_rsa_mgf1_xor(mgf_hash, (TC_bytes){encoded + 1, h}, db, db_length, block, workspace, work);
  if (result != TC_RSA_OK)
    return result;
  return tc_rsa_mgf1_xor(mgf_hash, (TC_bytes){db, db_length}, encoded + 1, h, block, workspace,
                         work);
}

#endif

#if TC_RSA_ENABLE_USE || TC_RSA_OAEP_DECRYPT_MASK
TC_RSA_result tc_rsa_oaep_decode(const TC_RSA_oaep_options* options, TC_buffer input,
                                 tc_rsa_hash_scratch hashes, uint32_t* work, TC_bytes* message)
{
  uint8_t* const encoded = input.data;
  const size_t length = input.capacity;
  const TC_bytes label = options->label;
  const TC_hash_algorithm hash = options->hash, mgf_hash = options->mgf_hash;
  uint8_t* const block = hashes.block;
  TC_hash_context* const workspace = hashes.context;
  tc_hash_info info;
  if (!encoded || (label.length && !label.data) || !block || !workspace || !work || !message)
    return TC_RSA_ARGUMENT;
  TC_RSA_result result = tc_rsa_oaep_prepare(length, hash, mgf_hash, label, work, &info);
  if (result != TC_RSA_OK)
    return result;
  const size_t h = info.digest_length, db_length = length - h - 1;
  uint8_t* db = encoded + h + 1;
  result =
      tc_rsa_mgf1_xor(mgf_hash, (TC_bytes){db, db_length}, encoded + 1, h, block, workspace, work);
  if (result != TC_RSA_OK)
    return result;
  result =
      tc_rsa_mgf1_xor(mgf_hash, (TC_bytes){encoded + 1, h}, db, db_length, block, workspace, work);
  if (result != TC_RSA_OK)
    return result;
  if (tc_hash_digest_parts(hash, &label, 1, block, workspace) != TC_OK)
    return TC_RSA_ERROR;
  unsigned difference = encoded[0];
  for (size_t i = 0; i < h; ++i)
    difference |= db[i] ^ block[i];
  TC_secure_zero(block, h);
  size_t start = 0;
  unsigned searching = 1;
  for (size_t i = h; i < db_length; ++i) {
    const unsigned zero = (unsigned)(((uint32_t)db[i] - 1u) >> 31);
    const unsigned one = (unsigned)(((uint32_t)(db[i] ^ 1u) - 1u) >> 31);
    const size_t take = (size_t)0 - (size_t)(searching & one);
    start = (start & ~take) | ((i + 1) & take);
    difference |= searching & ((zero | one) ^ 1u);
    searching &= one ^ 1u;
  }
  /* Only the final padding verdict and a successful message length are
   * visible to the caller. Keep the whole padding scan inside the boundary. */
  const int invalid = (difference | searching) != 0;
  TC_TEST_DECLASSIFY(invalid);
  if (invalid)
    return TC_RSA_INVALID;
  TC_TEST_DECLASSIFY(start);
  *message = (TC_bytes){db + start, db_length - start};
  return TC_RSA_OK;
}
#endif
#endif
