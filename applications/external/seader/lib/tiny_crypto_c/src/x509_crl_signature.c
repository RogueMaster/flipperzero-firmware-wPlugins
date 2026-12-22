/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include <tiny_crypto/x509_crl_source.h>
#if TC_X509_NEEDS_CRL_RESOLVE || TC_ENABLE_X509_CRL_VERIFY_PREPARED
#include "pki_signature_internal.h"
#include "pki_status_internal.h"
#include "x509_crl_internal.h"
#include "x509_signature_internal.h"

TC_X509_signature_result tc_x509_crl_digest_signature(const TC_X509_crl* crl,
                                                      TC_hash_algorithm hash, TC_bytes digest,
                                                      const TC_X509_public_key* key,
                                                      const TC_X509_signature_provider* provider,
                                                      size_t* work)
{
  TC_signature_algorithm algorithm;
  TC_TLV_result result = tc_pki_signature_resolve(&crl->signature_algorithm, key, &algorithm);
  if (result != TC_TLV_OK)
    return tc_pki_signature_error(result);
  if (hash != algorithm.hash)
    return TC_X509_SIGNATURE_INVALID;
  return tc_x509_signature_verify_digest(digest, &algorithm, crl->signature, key, provider, work);
}

#if TC_ENABLE_X509_CRL_VERIFY_PREPARED
#include "pki_storage_internal.h"

TC_X509_signature_result TC_X509_crl_verify_prepared(const TC_X509_crl_record* record,
                                                     const TC_X509_public_key* key,
                                                     const TC_X509_signature_provider* provider,
                                                     size_t* work)
{
  if (!record || !key || !work)
    return TC_X509_SIGNATURE_ERROR;
  const TC_X509_crl* crl = &record->crl;
  const TC_X509_crl_prepared* prepared = crl->prepared;
  if (!prepared || crl->encoded.length || crl->tbs.length || crl->revoked.length ||
      !crl->issuer.length || !crl->signature.length || !crl->signature_algorithm.oid.length ||
      !prepared->digest.length)
    return TC_X509_SIGNATURE_ERROR;
  if (!provider || !provider->verify_digest)
    return TC_X509_SIGNATURE_UNSUPPORTED;

  const TC_bytes fields[] = {crl->issuer,
                             crl->extensions,
                             crl->signature,
                             prepared->digest,
                             crl->signature_algorithm.oid,
                             crl->signature_algorithm.parameters,
                             key->algorithm.oid,
                             key->algorithm.parameters,
                             key->key,
                             key->modulus,
                             key->exponent,
                             key->curve_oid};
  TC_bytes output;
  tc_pki_storage_plan plan;
  tc_pki_storage_plan_begin(&plan, &output, 1, SIZE_MAX);
  TC_PKI_PLAN_WRITE(&plan, work, 1);
  tc_pki_storage_plan_seal(&plan);
  TC_PKI_PLAN_INPUT(&plan, record, 1);
  TC_PKI_PLAN_INPUT(&plan, prepared, 1);
  TC_PKI_PLAN_INPUT(&plan, prepared->targets, prepared->count);
  TC_PKI_PLAN_INPUT(&plan, prepared->matches, prepared->count);
  TC_PKI_PLAN_INPUT(&plan, key, 1);
  TC_PKI_PLAN_INPUT(&plan, provider, 1);
  tc_pki_storage_plan_input_spans(&plan, fields, sizeof fields / sizeof *fields);
  if (tc_pki_storage_plan_finish(&plan, NULL) != TC_TLV_OK)
    return TC_X509_SIGNATURE_ERROR;

  if (tc_pki_work_charge(work, tc_pki_storage_plan_used(&plan)) != TC_TLV_OK ||
      tc_pki_work_charge(work, crl->signature_algorithm.oid.length) != TC_TLV_OK ||
      tc_pki_work_charge(work, crl->signature_algorithm.parameters.length) != TC_TLV_OK ||
      tc_pki_work_charge(work, key->algorithm.parameters.length) != TC_TLV_OK)
    return TC_X509_SIGNATURE_LIMIT;
  return tc_x509_crl_digest_signature(crl, prepared->hash, prepared->digest, key, provider, work);
}
#endif
#endif
