/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Storage preflight shared by operations that write caller-owned buffers. */
#include <tiny_crypto/common.h>
#if TC_ENABLE_PIV_CERTIFICATE_IDENTITY || TC_ENABLE_X509_OCSP_REQUEST_FROM_CERTIFICATE ||          \
    TC_ENABLE_PIV_SECURITY_AUTHENTICATION || TC_ENABLE_X509_OCSP_VERIFY ||                         \
    TC_ENABLE_X509_CRL_PREPARE_MEMORY || TC_ENABLE_X509_CRL_PREPARE_SOURCE ||                      \
    TC_ENABLE_CMS_ATTRIBUTES_BER || TC_ENABLE_CMS_ATTRIBUTES_DER || TC_PIV_ENABLE_CMS_CHUID ||     \
    TC_PIV_ENABLE_CMS_SECURITY || TC_PIV_ENABLE_CMS_BIOMETRIC || TC_ENABLE_CMS ||                  \
    TC_ENABLE_CMS_SIGNED_DATA_BER || TC_ENABLE_CMS_SIGNED_DATA_DER || TC_ENABLE_CMS_SIGNERS_BER || \
    TC_ENABLE_CMS_SIGNERS_DER || TC_ENABLE_CMS_SIGNER_VERIFY_CONTENT ||                            \
    TC_ENABLE_CMS_SIGNER_VERIFY_DIGEST || TC_ENABLE_CMS_VALIDATION || TC_ENABLE_CREDENTIAL ||      \
    TC_ENABLE_KEY_CHALLENGE || TC_ENABLE_LDS || TC_ENABLE_PIV_CVC || TC_ENABLE_PIV_OBJECTS ||      \
    TC_ENABLE_TRUST_ANCHOR_FORMAT || TC_ENABLE_X509 || TC_ENABLE_X509_ANCHOR_CONVERSION ||         \
    TC_ENABLE_X509_CERTIFICATE || TC_ENABLE_X509_CRL_EXTENSIONS || TC_ENABLE_X509_CRL_READ ||      \
    TC_ENABLE_X509_CRL_INDEX || TC_ENABLE_X509_NATIVE_PROVIDER || TC_ENABLE_X509_OCSP_READ ||      \
    TC_ENABLE_X509_PATH || TC_ENABLE_X509_PATH_DISCOVER || TC_ENABLE_X509_PATH_DISCOVER_SOURCE ||  \
    TC_ENABLE_CMS_SIGNER_PATH || TC_ENABLE_CMS_SIGNED_DATA_PATH || TC_ENABLE_X509_PATH_VALIDATE || \
    TC_ENABLE_X509_REVOCATION || TC_ENABLE_X509_SIGNATURE || TC_RSA_PUBLIC_EXP_MASK ||             \
    TC_RSA_PRIVATE_EXP_MASK || TC_RSA_ENCODE_V15_MASK || TC_RSA_PSS_ENCODE_MASK ||                 \
    TC_RSA_KEY_INSPECTION_MASK
#include "pki_storage_internal.h"

void tc_pki_storage_plan_begin(tc_pki_storage_plan* plan, TC_bytes* writes, size_t capacity,
                               size_t budget)
{
  plan->writes = writes;
  plan->count = 0;
  plan->capacity = capacity;
  plan->budget = budget;
  plan->initial_budget = budget;
  plan->sealed = 0;
  plan->status = writes || !capacity ? TC_TLV_OK : TC_TLV_ARGUMENT;
}

void tc_pki_storage_plan_write(tc_pki_storage_plan* plan, const void* data, size_t count,
                               size_t width)
{
  if (plan->status != TC_TLV_OK)
    return;
  if (plan->sealed || plan->count == plan->capacity) {
    plan->status = TC_TLV_ARGUMENT;
    return;
  }
  plan->status = tc_pki_storage_span(data, count, width, &plan->writes[plan->count]);
  if (plan->status == TC_TLV_OK)
    ++plan->count;
}

void tc_pki_storage_plan_write_span(tc_pki_storage_plan* plan, TC_bytes write)
{
  tc_pki_storage_plan_write(plan, write.data, write.length, 1);
}

void tc_pki_storage_plan_fail(tc_pki_storage_plan* plan, TC_TLV_result status)
{
  if (plan->status == TC_TLV_OK)
    plan->status = status;
}

void tc_pki_storage_plan_seal(tc_pki_storage_plan* plan)
{
  size_t i;
  if (plan->status != TC_TLV_OK)
    return;
  for (i = 0; i < plan->count && plan->status == TC_TLV_OK; ++i)
    plan->status = tc_pki_storage_input(plan->writes, i, plan->writes[i], &plan->budget);
  plan->sealed = 1;
}

void tc_pki_storage_plan_input_span(tc_pki_storage_plan* plan, TC_bytes input)
{
  if (plan->status != TC_TLV_OK)
    return;
  if (!plan->sealed) {
    plan->status = TC_TLV_ARGUMENT;
    return;
  }
  plan->status = tc_pki_storage_input(plan->writes, plan->count, input, &plan->budget);
}

void tc_pki_storage_plan_input(tc_pki_storage_plan* plan, const void* data, size_t count,
                               size_t width)
{
  TC_bytes input;
  if (plan->status != TC_TLV_OK)
    return;
  plan->status = tc_pki_storage_span(data, count, width, &input);
  tc_pki_storage_plan_input_span(plan, input);
}

void tc_pki_storage_plan_input_spans(tc_pki_storage_plan* plan, const TC_bytes* inputs,
                                     size_t count)
{
  size_t i;
  for (i = 0; i < count && plan->status == TC_TLV_OK; ++i)
    tc_pki_storage_plan_input_span(plan, inputs[i]);
}

TC_TLV_result tc_pki_storage_plan_finish(const tc_pki_storage_plan* plan, size_t* work)
{
  if (plan->status == TC_TLV_OK && work)
    *work = plan->budget;
  return plan->status;
}

size_t tc_pki_storage_plan_used(const tc_pki_storage_plan* plan)
{
  return plan->initial_budget - plan->budget;
}
#endif
