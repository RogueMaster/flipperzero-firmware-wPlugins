/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 * Encode PKCS #1 v1.5 representatives for software or hardware signers. */
#include <tiny_crypto/rsa.h>

#if TC_ENABLE_RSA && (TC_RSA_ENABLE_USE || TC_RSA_ENCODE_V15_MASK || TC_RSA_VERIFY_V15_MASK ||     \
                      TC_RSA_VERIFY_V15_PREPARED_MASK || TC_RSA_SIGN_V15_MASK)
#define TC_MP_WORD_BITS TC_RSA_WORD_BITS
#include "rsa_internal.h"

uint32_t TC_RSA_encode_v15_work(const TC_RSA_v15_options* options, size_t modulus_bytes)
{
  tc_hash_info info;
  if (!options || !tc_hash_info_get(options->hash, &info))
    return 0;
#if TC_RSA_ENABLE_USE
  const unsigned allowed = TC_RSA_ENABLED_WIDTHS;
#else
  const tc_rsa_v15_widths widths = tc_rsa_v15_selection(options->hash);
  const unsigned allowed =
      widths.encode | widths.verify | widths.prepared | widths.sign_full | widths.sign_crt;
#endif
  if (!(allowed & tc_rsa_modulus_mask(modulus_bytes)))
    return 0;
  return (uint32_t)modulus_bytes;
}

#if TC_RSA_ENCODE_V15_MASK
TC_RSA_result TC_RSA_encode_v15_digest(const TC_RSA_v15_options* options, TC_bytes digest,
                                       TC_buffer encoded, TC_work_budget* work)
{
  tc_hash_info info;
  tc_rsa_storage storage;
  tc_rsa_storage_begin_without_workspace(&storage);
  tc_rsa_storage_output(&storage, encoded);
  tc_rsa_storage_write(&storage, work, sizeof *work);
  tc_rsa_storage_seal(&storage);
  tc_rsa_storage_input(&storage, options, sizeof *options);
  tc_rsa_storage_required(&storage, digest);
  if (tc_rsa_storage_finish(&storage) != TC_RSA_OK)
    return TC_RSA_ARGUMENT;
  if (!tc_hash_info_get(options->hash, &info))
    return TC_RSA_UNSUPPORTED;
  if (digest.length != info.digest_length)
    return TC_RSA_ARGUMENT;
  if (!(tc_rsa_v15_selection(options->hash).encode & tc_rsa_modulus_mask(encoded.capacity)))
    return TC_RSA_UNSUPPORTED;
  if (work->remaining < encoded.capacity)
    return TC_RSA_LIMIT;
  work->remaining -= (uint32_t)encoded.capacity;
  return tc_rsa_v15_encode(encoded.data, encoded.capacity, info.digest_info.data,
                           info.digest_info.length, digest.data, digest.length) == TC_OK
             ? TC_RSA_OK
             : TC_RSA_ARGUMENT;
}
#endif
#endif
