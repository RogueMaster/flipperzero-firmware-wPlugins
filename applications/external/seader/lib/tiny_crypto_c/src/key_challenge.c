/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include <tiny_crypto/common.h>
#if TC_ENABLE_KEY_CHALLENGE
#include <tiny_crypto/key_challenge.h>
#include "key_challenge_internal.h"
#include "x509_signature_internal.h"
#include "internal.h"
#include "hash_info_internal.h"
#include "pki_budget_internal.h"
#if TC_ENABLE_TWIC_NEXGEN_KEY_PROOF
#include "hash_dispatch_internal.h"
#endif

enum { KEY_CHALLENGE_ACTIVE = 0x4b455943u };

static size_t challenge_digest_length(TC_hash_algorithm hash)
{
  tc_hash_info info;
  return tc_hash_info_get(hash, &info) ? info.digest_length : 0;
}

/* Resolve the digest and challenge sizes and the RSA encoding work. Every
 * returned size fits the workspace. */
static TC_key_challenge_result challenge_parameters(const TC_X509_public_key* key,
                                                    const TC_key_challenge_options* options,
                                                    size_t* digest_length, size_t* challenge_length,
                                                    uint32_t* encoding_work)
{
  const TC_signature_algorithm* signature = &options->signature;
  *digest_length = challenge_digest_length(signature->hash);
  *encoding_work = 0;
  const int pss = signature->scheme == TC_SIGNATURE_RSA_PSS;
  if (!*digest_length ||
      (!pss && (signature->mgf_hash != TC_HASH_UNKNOWN || signature->salt_length)))
    return TC_KEY_CHALLENGE_UNSUPPORTED;
  if (key->type == TC_KEY_RSA && (signature->scheme == TC_SIGNATURE_RSA_V15 || pss)) {
#if !TC_KEY_CHALLENGE_RSA_WIDTHS
    return TC_KEY_CHALLENGE_UNSUPPORTED;
#else
    if (key->bits % 8u || key->modulus.length != key->bits / 8u ||
        key->modulus.length > TC_KEY_CHALLENGE_MAX_INPUT_BYTES)
      return TC_KEY_CHALLENGE_UNSUPPORTED;
    *challenge_length = key->modulus.length;
    if (pss) {
#if TC_KEY_CHALLENGE_RSA_PSS_WIDTHS
      if (signature->salt_length > TC_KEY_CHALLENGE_MAX_SALT_BYTES)
        return TC_KEY_CHALLENGE_UNSUPPORTED;
      const TC_RSA_pss_options rsa_options = {signature->hash, signature->mgf_hash,
                                              (size_t)signature->salt_length};
      *encoding_work = TC_RSA_encode_pss_work(&rsa_options, *challenge_length);
#endif
    } else {
#if TC_KEY_CHALLENGE_RSA_V15_WIDTHS
      const TC_RSA_v15_options rsa_options = {signature->hash};
      *encoding_work = TC_RSA_encode_v15_work(&rsa_options, *challenge_length);
#endif
    }
    return *encoding_work ? TC_KEY_CHALLENGE_OK : TC_KEY_CHALLENGE_UNSUPPORTED;
#endif
  }
  if (TC_KEY_CHALLENGE_ENABLE_ECDSA && key->type == TC_KEY_EC &&
      signature->scheme == TC_SIGNATURE_ECDSA) {
    /* The provider decides at verify whether it implements an identified
     * curve. An unidentified curve has no provider that can verify it. */
    if (key->curve == TC_EC_UNKNOWN)
      return TC_KEY_CHALLENGE_UNSUPPORTED;
    *challenge_length = *digest_length;
    return TC_KEY_CHALLENGE_OK;
  }
  return TC_KEY_CHALLENGE_UNSUPPORTED;
}

static int prepare_storage_valid(const TC_X509_public_key* key,
                                 const TC_key_challenge_options* options, TC_random_source random,
                                 const TC_key_challenge_workspace* workspace,
                                 const TC_work_budget* work, const TC_bytes* out, TC_buffer message)
{
  const TC_bytes writable[] = {{(const uint8_t*)workspace, sizeof *workspace},
                               {(const uint8_t*)out, sizeof *out},
                               {(const uint8_t*)work, sizeof *work},
                               {message.data, message.capacity}};
  const TC_bytes input[] = {{(const uint8_t*)key, sizeof *key},
                            {(const uint8_t*)options, sizeof *options},
                            {(const uint8_t*)random.context, random.context ? 1u : 0u},
                            key->algorithm.oid,
                            key->algorithm.parameters,
                            key->key,
                            key->modulus,
                            key->exponent,
                            key->curve_oid};
  return tc_internal_writes_disjoint(writable, sizeof writable / sizeof *writable, input,
                                     sizeof input / sizeof *input);
}

void TC_key_challenge_clear(TC_key_challenge_workspace* workspace)
{
  if (workspace)
    TC_secure_zero(workspace, sizeof *workspace);
}

static TC_status challenge_fill_digest(TC_random_source random, TC_buffer message, uint8_t* digest,
                                       size_t digest_length, TC_hash_algorithm algorithm,
                                       TC_work_budget* work)
{
#if TC_ENABLE_TWIC_NEXGEN_KEY_PROOF
  if (message.capacity) {
    const uint32_t length = (uint32_t)message.capacity;
    work->remaining -= length;
    TC_status result = random.fill(random.context, message.data, message.capacity);
    if (result == TC_OK) {
      TC_hash_context hash;
      const TC_bytes input = {message.data, message.capacity};
      work->remaining -= length;
      result = tc_hash_digest_parts(algorithm, &input, 1, digest, &hash);
    }
    TC_secure_zero(message.data, message.capacity);
    return result;
  }
#else
  (void)message;
  (void)algorithm;
#endif
  work->remaining -= (uint32_t)digest_length;
  return random.fill(random.context, digest, digest_length);
}

static TC_key_challenge_result key_challenge_prepare(const TC_X509_public_key* key,
                                                     const TC_key_challenge_options* options,
                                                     TC_random_source random, TC_buffer message,
                                                     TC_key_challenge_workspace* workspace,
                                                     TC_work_budget* work, TC_bytes* out)
{
  size_t digest_length, challenge_length;
  uint32_t encoding_work;
  TC_bytes challenge;
  if (!key || !options || !random.fill || !workspace || !work || !out ||
      !prepare_storage_valid(key, options, random, workspace, work, out, message))
    return TC_KEY_CHALLENGE_ARGUMENT;
  TC_key_challenge_result result =
      challenge_parameters(key, options, &digest_length, &challenge_length, &encoding_work);
  if (result != TC_KEY_CHALLENGE_OK)
    return result;
  /* challenge_parameters bounded the salt by TC_KEY_CHALLENGE_MAX_SALT_BYTES. */
  const size_t salt_length = options->signature.scheme == TC_SIGNATURE_RSA_PSS
                                 ? (size_t)options->signature.salt_length
                                 : 0;
  const uint32_t digest_work =
      message.capacity ? 2u * (uint32_t)message.capacity : (uint32_t)digest_length;
  const uint32_t preparation_work = digest_work + (uint32_t)salt_length;
  if (work->remaining < preparation_work || work->remaining - preparation_work < encoding_work)
    return TC_KEY_CHALLENGE_LIMIT;

  TC_key_challenge_clear(workspace);
  if (challenge_fill_digest(random, message, workspace->digest, digest_length,
                            options->signature.hash, work) != TC_OK) {
    TC_key_challenge_clear(workspace);
    return TC_KEY_CHALLENGE_ERROR;
  }
  if (key->type == TC_KEY_RSA) {
#if TC_KEY_CHALLENGE_RSA_WIDTHS
    TC_RSA_result encoded = TC_RSA_UNSUPPORTED;
    if (options->signature.scheme == TC_SIGNATURE_RSA_PSS) {
#if TC_KEY_CHALLENGE_RSA_PSS_WIDTHS
      uint8_t salt[TC_KEY_CHALLENGE_MAX_SALT_BYTES];
      work->remaining -= (uint32_t)salt_length;
      if (salt_length && random.fill(random.context, salt, salt_length) != TC_OK) {
        TC_secure_zero(salt, sizeof salt);
        TC_key_challenge_clear(workspace);
        return TC_KEY_CHALLENGE_ERROR;
      }
      const TC_RSA_pss_options rsa_options = {options->signature.hash, options->signature.mgf_hash,
                                              salt_length};
      encoded = TC_RSA_encode_pss_digest(&rsa_options, (TC_bytes){workspace->digest, digest_length},
                                         (TC_bytes){salt, salt_length},
                                         (TC_buffer){workspace->challenge, challenge_length}, work);
      TC_secure_zero(salt, sizeof salt);
#endif
    } else {
#if TC_KEY_CHALLENGE_RSA_V15_WIDTHS
      const TC_RSA_v15_options rsa_options = {options->signature.hash};
      encoded = TC_RSA_encode_v15_digest(&rsa_options, (TC_bytes){workspace->digest, digest_length},
                                         (TC_buffer){workspace->challenge, challenge_length}, work);
#endif
    }
    if (encoded != TC_RSA_OK) {
      TC_key_challenge_clear(workspace);
      return encoded == TC_RSA_LIMIT         ? TC_KEY_CHALLENGE_LIMIT
             : encoded == TC_RSA_UNSUPPORTED ? TC_KEY_CHALLENGE_UNSUPPORTED
             : encoded == TC_RSA_ARGUMENT    ? TC_KEY_CHALLENGE_ARGUMENT
                                             : TC_KEY_CHALLENGE_ERROR;
    }
    challenge = (TC_bytes){workspace->challenge, challenge_length};
#else
    TC_key_challenge_clear(workspace);
    return TC_KEY_CHALLENGE_UNSUPPORTED;
#endif
  } else
    challenge = (TC_bytes){workspace->digest, digest_length};
  workspace->signature = options->signature;
  workspace->digest_length = digest_length;
  workspace->state = KEY_CHALLENGE_ACTIVE;
  *out = challenge;
  return TC_KEY_CHALLENGE_OK;
}

TC_key_challenge_result TC_key_challenge_prepare(const TC_X509_public_key* key,
                                                 const TC_key_challenge_options* options,
                                                 TC_random_source random,
                                                 TC_key_challenge_workspace* workspace,
                                                 TC_work_budget* work, TC_bytes* out)
{
  return key_challenge_prepare(key, options, random, (TC_buffer){NULL, 0}, workspace, work, out);
}

#if TC_ENABLE_TWIC_NEXGEN_KEY_PROOF
TC_key_challenge_result tc_key_challenge_prepare_random_message(
    const TC_X509_public_key* key, const TC_key_challenge_options* options, TC_random_source random,
    TC_buffer message, TC_key_challenge_workspace* workspace, TC_work_budget* work, TC_bytes* out)
{
  if (!options || !message.data || !message.capacity ||
      message.capacity > (UINT32_MAX - TC_KEY_CHALLENGE_MAX_SALT_BYTES) / 2u)
    return TC_KEY_CHALLENGE_ARGUMENT;
  return key_challenge_prepare(key, options, random, message, workspace, work, out);
}
#endif

TC_key_challenge_result TC_key_challenge_verify(const TC_X509_public_key* key, TC_bytes signature,
                                                const TC_X509_signature_provider* provider,
                                                TC_key_challenge_workspace* workspace,
                                                TC_work_budget* work)
{
  TC_key_challenge_result result = TC_KEY_CHALLENGE_ARGUMENT;
  if (!workspace || workspace->state != KEY_CHALLENGE_ACTIVE)
    return result;
  if (!key || !provider || !work || !signature.data || !signature.length)
    goto cleanup;
  const TC_bytes writable[] = {{(const uint8_t*)workspace, sizeof *workspace},
                               {(const uint8_t*)work, sizeof *work}};
  const TC_bytes input[] = {
      {(const uint8_t*)key, sizeof *key}, {(const uint8_t*)provider, sizeof *provider}, signature};
  if (!tc_internal_writes_disjoint(writable, 2, input, 3))
    goto cleanup;
  const size_t lent = tc_pki_work_lend(work);
  size_t left = lent;
  const TC_X509_signature_result verified =
      tc_x509_signature_verify_digest((TC_bytes){workspace->digest, workspace->digest_length},
                                      &workspace->signature, signature, key, provider, &left);
  tc_pki_work_settle(work, lent, left);
  result = TC_KEY_CHALLENGE_ERROR;
  switch (verified) {
  case TC_X509_SIGNATURE_VALID:
    result = TC_KEY_CHALLENGE_OK;
    break;
  case TC_X509_SIGNATURE_INVALID:
    result = TC_KEY_CHALLENGE_INVALID;
    break;
  case TC_X509_SIGNATURE_UNSUPPORTED:
    result = TC_KEY_CHALLENGE_UNSUPPORTED;
    break;
  case TC_X509_SIGNATURE_LIMIT:
    result = TC_KEY_CHALLENGE_LIMIT;
    break;
  default:
    break;
  }
cleanup:
  TC_key_challenge_clear(workspace);
  return result;
}
#endif
