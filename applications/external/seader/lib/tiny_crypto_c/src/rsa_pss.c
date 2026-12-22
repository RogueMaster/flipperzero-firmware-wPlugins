/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * EMSA-PSS encoding, verification and work sizing. */
#include <tiny_crypto/rsa.h>
#if TC_ENABLE_RSA && (TC_RSA_ENABLE_USE || TC_RSA_PSS_MASK)
#define TC_MP_WORD_BITS TC_RSA_WORD_BITS
#include "rsa_internal.h"
#include "rsa_padding_internal.h"

uint32_t TC_RSA_encode_pss_work(const TC_RSA_pss_options* options, size_t modulus_bytes)
{
  size_t cost = 0;
  if (!options || !tc_rsa_supported_modulus_size(modulus_bytes))
    return 0;
#if !TC_RSA_ENABLE_USE
  const uint32_t pairs = TC_RSA_HASH_PAIRS_AT(PSS_ENCODE, modulus_bytes) |
                         TC_RSA_HASH_PAIRS_AT(PSS_VERIFY, modulus_bytes) |
                         TC_RSA_HASH_PAIRS_AT(PSS_VERIFY_PREPARED, modulus_bytes) |
                         TC_RSA_HASH_PAIRS_AT(PSS_SIGN_FULL, modulus_bytes) |
                         TC_RSA_HASH_PAIRS_AT(PSS_SIGN_CRT, modulus_bytes);
  if (!tc_rsa_hash_pair_enabled(pairs, options->hash, options->mgf_hash))
    return 0;
#endif
  /* Sequence the cost call before reading cost: argument order is unspecified. */
  const TC_RSA_result result = tc_rsa_pss_cost(modulus_bytes, modulus_bytes * 8 - 1, options->hash,
                                               options->mgf_hash, options->salt_length, &cost);
  return tc_rsa_work_value(result, cost);
}

/* Validate EMSA-PSS parameters (RFC 8017 section 9.1) and return the work
 * charged before MGF1: the encoded message, salt, digest and the fixed
 * 8-byte prefix plus one hash invocation. */
static TC_RSA_result tc_rsa_pss_parameters(size_t length, size_t bits, TC_hash_algorithm hash,
                                           TC_hash_algorithm mgf_hash, size_t salt_length,
                                           tc_hash_info* info, size_t* cost)
{
  if (!tc_hash_info_get(hash, info) || !tc_hash_available(hash) || !tc_hash_available(mgf_hash))
    return TC_RSA_UNSUPPORTED;
  if (!bits || length != bits / 8 + (bits % 8 != 0) || length < info->digest_length + 2 ||
      salt_length > length - info->digest_length - 2)
    return TC_RSA_INVALID;
  if (salt_length > SIZE_MAX - info->digest_length - 9 ||
      length > SIZE_MAX - salt_length - info->digest_length - 9)
    return TC_RSA_LIMIT;
  *cost = length + salt_length + info->digest_length + 9;
  return TC_RSA_OK;
}

/* Total work of a successful tc_rsa_pss_encode or tc_rsa_pss_check. */
TC_RSA_result tc_rsa_pss_cost(size_t length, size_t bits, TC_hash_algorithm hash,
                              TC_hash_algorithm mgf_hash, size_t salt_length, size_t* cost)
{
  tc_hash_info info;
  size_t mask_cost;
  TC_RSA_result result =
      tc_rsa_pss_parameters(length, bits, hash, mgf_hash, salt_length, &info, cost);
  if (result != TC_RSA_OK)
    return result;
  result =
      tc_rsa_mgf1_cost(mgf_hash, info.digest_length, length - info.digest_length - 1, &mask_cost);
  if (result != TC_RSA_OK)
    return result;
  if (mask_cost > SIZE_MAX - *cost)
    return TC_RSA_LIMIT;
  *cost += mask_cost;
  return TC_RSA_OK;
}

/* Check PSS arguments and report the encode or verify cost without charging
 * it. info and cost are valid on OK. */
static TC_RSA_result tc_rsa_pss_plan(size_t length, size_t bits, TC_hash_algorithm hash,
                                     TC_hash_algorithm mgf_hash, size_t digest_length,
                                     size_t salt_length, tc_hash_info* info, size_t* cost)
{
  TC_RSA_result result =
      tc_rsa_pss_parameters(length, bits, hash, mgf_hash, salt_length, info, cost);
  if (result != TC_RSA_UNSUPPORTED && digest_length != info->digest_length)
    return TC_RSA_ARGUMENT;
  return result;
}

static TC_RSA_result tc_rsa_pss_prepare(size_t length, size_t bits, TC_hash_algorithm hash,
                                        TC_hash_algorithm mgf_hash, size_t digest_length,
                                        size_t salt_length, uint32_t* work, tc_hash_info* info)
{
  size_t cost;
  TC_RSA_result result =
      tc_rsa_pss_plan(length, bits, hash, mgf_hash, digest_length, salt_length, info, &cost);
  if (result != TC_RSA_OK)
    return result;
  if (cost > *work)
    return TC_RSA_LIMIT;
  *work -= (uint32_t)cost; /* cost <= *work, checked above. */
  return TC_RSA_OK;
}

static TC_status tc_rsa_pss_hash(TC_hash_algorithm hash, TC_bytes digest, TC_bytes salt,
                                 uint8_t* output, TC_hash_context* workspace)
{
  static const uint8_t zeros[8] = {0};
  TC_bytes parts[] = {{zeros, sizeof zeros}, digest, salt};
  return tc_hash_digest_parts(hash, parts, 3, output, workspace);
}

#if TC_RSA_ENABLE_USE || TC_RSA_PSS_ENCODE_MASK || TC_RSA_PSS_SIGN_MASK
TC_RSA_result tc_rsa_pss_encode(const TC_RSA_pss_options* options, TC_buffer output, size_t bits,
                                TC_bytes digest, TC_bytes salt, tc_rsa_hash_scratch hashes,
                                uint32_t* work)
{
  uint8_t* const encoded = output.data;
  const size_t length = output.capacity;
  const TC_hash_algorithm hash = options->hash, mgf_hash = options->mgf_hash;
  uint8_t* const block = hashes.block;
  TC_hash_context* const workspace = hashes.context;
  tc_hash_info info;
  TC_bytes h;
  TC_RSA_result result;
  size_t db_length, padding;
  if (!encoded || !digest.data || (salt.length && !salt.data) || !block || !workspace || !work)
    return TC_RSA_ARGUMENT;
  result =
      tc_rsa_pss_prepare(length, bits, hash, mgf_hash, digest.length, salt.length, work, &info);
  if (result != TC_RSA_OK)
    return result;
  db_length = length - info.digest_length - 1;
  padding = db_length - salt.length - 1;
  if (tc_rsa_pss_hash(hash, digest, salt, encoded + db_length, workspace) != TC_OK)
    return TC_RSA_ERROR;
  memset(encoded, 0, padding);
  encoded[padding] = 1;
  if (salt.length)
    memcpy(encoded + padding + 1, salt.data, salt.length);
  h = (TC_bytes){encoded + db_length, info.digest_length};
  result = tc_rsa_mgf1_xor(mgf_hash, h, encoded, db_length, block, workspace, work);
  if (result != TC_RSA_OK)
    return result;
  encoded[0] &= (uint8_t)(0xffu >> ((8 - bits % 8) % 8));
  encoded[length - 1] = 0xbc;
  return TC_RSA_OK;
}
#endif

#if TC_RSA_ENABLE_USE || TC_RSA_PSS_VERIFICATION_MASK
TC_RSA_result tc_rsa_pss_check(const TC_RSA_pss_options* options, TC_buffer message, size_t bits,
                               TC_bytes digest, tc_rsa_hash_scratch hashes, uint32_t* work)
{
  uint8_t* const encoded = message.data;
  const size_t length = message.capacity, salt_length = options->salt_length;
  const TC_hash_algorithm hash = options->hash, mgf_hash = options->mgf_hash;
  uint8_t* const block = hashes.block;
  TC_hash_context* const workspace = hashes.context;
  tc_hash_info info;
  TC_RSA_result result;
  size_t db_length, padding;
  unsigned difference = 0, unused;
  uint8_t allowed;
  TC_bytes h;
  if (!encoded || !digest.data || !block || !workspace || !work)
    return TC_RSA_ARGUMENT;
  result =
      tc_rsa_pss_prepare(length, bits, hash, mgf_hash, digest.length, salt_length, work, &info);
  if (result != TC_RSA_OK)
    return result;
  unused = (unsigned)((8 - bits % 8) % 8);
  allowed = (uint8_t)(0xffu >> unused);
  difference |= encoded[length - 1] ^ 0xbcu;
  difference |= encoded[0] & (uint8_t)~allowed;
  db_length = length - info.digest_length - 1;
  h = (TC_bytes){encoded + db_length, info.digest_length};
  result = tc_rsa_mgf1_xor(mgf_hash, h, encoded, db_length, block, workspace, work);
  if (result != TC_RSA_OK)
    return result;
  encoded[0] &= allowed;
  padding = db_length - salt_length - 1;
  for (size_t i = 0; i < padding; ++i)
    difference |= encoded[i];
  difference |= encoded[padding] ^ 1u;
  if (tc_rsa_pss_hash(hash, digest, (TC_bytes){encoded + padding + 1, salt_length}, block,
                      workspace) != TC_OK) {
    TC_secure_zero(block, info.digest_length);
    return TC_RSA_ERROR;
  }
  for (size_t i = 0; i < info.digest_length; ++i)
    difference |= block[i] ^ h.data[i];
  TC_secure_zero(block, info.digest_length);
  return difference ? TC_RSA_INVALID : TC_RSA_OK;
}
#endif

#if TC_RSA_ENABLE_USE || TC_RSA_PSS_ENCODE_MASK
TC_RSA_result TC_RSA_encode_pss_digest(const TC_RSA_pss_options* options, TC_bytes digest,
                                       TC_bytes salt, TC_buffer encoded, TC_work_budget* work)
{
  tc_rsa_storage storage;
  tc_rsa_storage_begin_without_workspace(&storage);
  tc_rsa_storage_output(&storage, encoded);
  tc_rsa_storage_write(&storage, work, sizeof *work);
  tc_rsa_storage_seal(&storage);
  tc_rsa_storage_input(&storage, options, sizeof *options);
  tc_rsa_storage_required(&storage, digest);
  tc_rsa_storage_span(&storage, salt);
  if (tc_rsa_storage_finish(&storage) != TC_RSA_OK)
    return TC_RSA_ARGUMENT;
  if (salt.length != options->salt_length)
    return TC_RSA_ARGUMENT;
  TC_RSA_result result = tc_rsa_digest_length_check(options->hash, digest.length);
  if (result != TC_RSA_OK)
    return result;
  if (!tc_rsa_hash_pair_enabled(TC_RSA_HASH_PAIRS_AT(PSS_ENCODE, encoded.capacity), options->hash,
                                options->mgf_hash))
    return TC_RSA_UNSUPPORTED;
  /* The whole cost is checked first, so a short budget leaves output and work
   * unchanged. */
  size_t cost;
  result = tc_rsa_pss_cost(encoded.capacity, encoded.capacity * 8 - 1, options->hash,
                           options->mgf_hash, salt.length, &cost);
  if (result != TC_RSA_OK)
    return result;
  if (work->remaining < cost)
    return TC_RSA_LIMIT;
  TC_hash_context workspace;
  uint8_t block[64];
  result = tc_rsa_pss_encode(options, (TC_buffer){encoded.data, encoded.capacity},
                             encoded.capacity * 8 - 1, digest, salt,
                             (tc_rsa_hash_scratch){block, &workspace}, &work->remaining);
  if (result != TC_RSA_OK)
    TC_secure_zero(encoded.data, encoded.capacity);
  TC_secure_zero(block, sizeof block);
  TC_secure_zero(&workspace, sizeof workspace);
  return result;
}

#endif
#endif
