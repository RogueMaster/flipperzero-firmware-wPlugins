/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include "x509_signature_internal.h"
#if TC_ENABLE_X509 || (TC_ENABLE_X509_SIGNATURE && TC_X509_SIGNATURE_OPERATIONS) ||                \
    TC_X509_NEEDS_PATH || TC_ENABLE_KEY_CHALLENGE || TC_PIV_CVC_NEEDS_VERIFY ||                    \
    TC_CMS_NEEDS_VERIFY || TC_ENABLE_X509_CRL_VERIFY_PREPARED
#include "hash_info_internal.h"
#include "internal.h"
#include "pki_storage_internal.h"

static TC_X509_signature_result signature_callback_result(TC_X509_signature_result result,
                                                          size_t available, size_t* work)
{
  if (*work > available) {
    *work = 0;
    return TC_X509_SIGNATURE_ERROR;
  }
  switch (result) {
  case TC_X509_SIGNATURE_VALID:
  case TC_X509_SIGNATURE_INVALID:
  case TC_X509_SIGNATURE_UNSUPPORTED:
  case TC_X509_SIGNATURE_ERROR:
  case TC_X509_SIGNATURE_LIMIT:
    return result;
  default:
    return TC_X509_SIGNATURE_ERROR;
  }
}

/* Shared preflight for both verification forms. Every input range, the
 * signed data included, must be disjoint from work. Work is charged one unit
 * plus the length of each signed-data span and each charged field. The key's
 * modulus, exponent and curve_oid are sub-spans of key and are only checked
 * for overlap. LIMIT sets *work to 0. */
static TC_X509_signature_result signature_prepare(const TC_bytes* data, size_t data_count,
                                                  const TC_bytes* objects, size_t object_count,
                                                  const TC_bytes* charged, size_t charged_count,
                                                  const TC_X509_public_key* issuer_key,
                                                  size_t* work)
{
  const TC_bytes key_parts[] = {issuer_key->modulus, issuer_key->exponent, issuer_key->curve_oid};
  const TC_bytes* groups[] = {data, charged};
  const size_t counts[] = {data_count, charged_count};
  tc_pki_storage_plan plan;
  TC_bytes output;
  if (data_count > SIZE_MAX / sizeof *data)
    return TC_X509_SIGNATURE_ERROR;
  tc_pki_storage_plan_begin(&plan, &output, 1, SIZE_MAX);
  TC_PKI_PLAN_WRITE(&plan, work, 1);
  tc_pki_storage_plan_seal(&plan);
  tc_pki_storage_plan_input_spans(&plan, objects, object_count);
  TC_PKI_PLAN_INPUT(&plan, data, data_count);
  tc_pki_storage_plan_input_spans(&plan, data, data_count);
  tc_pki_storage_plan_input_spans(&plan, charged, charged_count);
  tc_pki_storage_plan_input_spans(&plan, key_parts, sizeof key_parts / sizeof *key_parts);
  if (tc_pki_storage_plan_finish(&plan, NULL) != TC_TLV_OK)
    return TC_X509_SIGNATURE_ERROR;
  for (size_t group = 0; group < 2; ++group)
    for (size_t i = 0; i < counts[group]; ++i) {
      const size_t length = groups[group][i].length;
      if (*work < 1 || *work - 1 < length) {
        *work = 0;
        return TC_X509_SIGNATURE_LIMIT;
      }
      *work -= 1 + length;
    }
  return TC_X509_SIGNATURE_VALID;
}

#if TC_ENABLE_X509 || TC_X509_SIG_SELECTED(DIGEST) || TC_ENABLE_KEY_CHALLENGE ||                   \
    TC_CMS_NEEDS_VERIFY || TC_ENABLE_X509_CRL_VERIFY_PREPARED || TC_X509_NEEDS_CRL_RESOLVE
TC_X509_signature_result
tc_x509_signature_verify_digest(TC_bytes digest, const TC_signature_algorithm* algorithm,
                                TC_bytes signature, const TC_X509_public_key* issuer_key,
                                const TC_X509_signature_provider* provider, size_t* work)
{
  tc_hash_info hash;
  size_t available;
  TC_X509_signature_result result;
  if (!algorithm || !issuer_key || !work)
    return TC_X509_SIGNATURE_ERROR;
  if (!provider || !provider->verify_digest)
    return TC_X509_SIGNATURE_UNSUPPORTED;
  const TC_bytes objects[] = {{(const uint8_t*)algorithm, sizeof *algorithm},
                              {(const uint8_t*)issuer_key, sizeof *issuer_key},
                              {(const uint8_t*)provider, sizeof *provider}};
  const TC_bytes charged[] = {signature, issuer_key->algorithm.oid,
                              issuer_key->algorithm.parameters, issuer_key->key};
  if (!signature.length || !issuer_key->key.length || !issuer_key->algorithm.oid.length)
    return TC_X509_SIGNATURE_ERROR;
  if (!tc_hash_info_get(algorithm->hash, &hash))
    return TC_X509_SIGNATURE_UNSUPPORTED;
  if (digest.length != hash.digest_length)
    return TC_X509_SIGNATURE_ERROR;
  result = signature_prepare(&digest, 1, objects, sizeof objects / sizeof *objects, charged,
                             sizeof charged / sizeof *charged, issuer_key, work);
  if (result != TC_X509_SIGNATURE_VALID)
    return result;
  available = *work;
  result =
      provider->verify_digest(provider->context, digest, algorithm, signature, issuer_key, work);
  return signature_callback_result(result, available, work);
}
#endif

#if TC_X509_SIG_SELECTED(DIGEST)
TC_X509_signature_result
TC_X509_signature_verify_digest(TC_bytes digest, const TC_signature_algorithm* algorithm,
                                TC_bytes signature, const TC_X509_public_key* issuer_key,
                                const TC_X509_signature_provider* provider, size_t* work)
{
  return tc_x509_signature_verify_digest(digest, algorithm, signature, issuer_key, provider, work);
}
#endif

#if TC_ENABLE_X509 || TC_X509_SIG_SELECTED(MESSAGE) || TC_X509_SIG_SELECTED(CERTIFICATE) ||        \
    TC_X509_NEEDS_PATH || TC_PIV_CVC_NEEDS_VERIFY
TC_X509_signature_result tc_x509_signature_verify_message(
    const TC_bytes* message, size_t count, const TC_DER_algorithm* algorithm, TC_bytes signature,
    const TC_X509_public_key* issuer_key, const TC_X509_signature_provider* provider, size_t* work)
{
  size_t available;
  TC_X509_signature_result result;
  if (!algorithm || !issuer_key || !work || (count && !message))
    return TC_X509_SIGNATURE_ERROR;
  if (!provider || !provider->verify)
    return TC_X509_SIGNATURE_UNSUPPORTED;
  const TC_bytes objects[] = {{(const uint8_t*)algorithm, sizeof *algorithm},
                              {(const uint8_t*)issuer_key, sizeof *issuer_key},
                              {(const uint8_t*)provider, sizeof *provider}};
  const TC_bytes charged[] = {signature,
                              algorithm->oid,
                              algorithm->parameters,
                              issuer_key->algorithm.oid,
                              issuer_key->algorithm.parameters,
                              issuer_key->key};
  if (!signature.length || !algorithm->oid.length || !issuer_key->algorithm.oid.length ||
      !issuer_key->key.length)
    return TC_X509_SIGNATURE_ERROR;
  result = signature_prepare(message, count, objects, sizeof objects / sizeof *objects, charged,
                             sizeof charged / sizeof *charged, issuer_key, work);
  if (result != TC_X509_SIGNATURE_VALID)
    return result;
  available = *work;
  result =
      provider->verify(provider->context, message, count, algorithm, signature, issuer_key, work);
  return signature_callback_result(result, available, work);
}
#endif

#if TC_X509_SIG_SELECTED(MESSAGE)
TC_X509_signature_result TC_X509_signature_verify_message(
    const TC_bytes* message, size_t count, const TC_DER_algorithm* algorithm, TC_bytes signature,
    const TC_X509_public_key* issuer_key, const TC_X509_signature_provider* provider, size_t* work)
{
  return tc_x509_signature_verify_message(message, count, algorithm, signature, issuer_key,
                                          provider, work);
}
#endif

#if TC_ENABLE_X509 || TC_X509_SIG_SELECTED(CERTIFICATE) || TC_X509_NEEDS_PATH
TC_X509_signature_result tc_x509_signature_verify(const TC_X509_certificate* certificate,
                                                  const TC_X509_public_key* issuer_key,
                                                  const TC_X509_signature_provider* provider,
                                                  size_t* work)
{
  if (!certificate || !issuer_key || !work)
    return TC_X509_SIGNATURE_ERROR;
  if (!provider || !provider->verify)
    return TC_X509_SIGNATURE_UNSUPPORTED;
  if (!certificate->tbs.length ||
      !tc_internal_ranges_disjoint(work, sizeof(*work), certificate, sizeof(*certificate)) ||
      !tc_internal_ranges_disjoint(work, sizeof(*work), certificate->encoded.data,
                                   certificate->encoded.length))
    return TC_X509_SIGNATURE_ERROR;
  return tc_x509_signature_verify_message(&certificate->tbs, 1, &certificate->signature_algorithm,
                                          certificate->signature, issuer_key, provider, work);
}
#endif

#if TC_X509_SIG_SELECTED(CERTIFICATE)
TC_X509_signature_result TC_X509_signature_verify(const TC_X509_certificate* certificate,
                                                  const TC_X509_public_key* issuer_key,
                                                  const TC_X509_signature_provider* provider,
                                                  size_t* work)
{
  return tc_x509_signature_verify(certificate, issuer_key, provider, work);
}
#endif
#endif
