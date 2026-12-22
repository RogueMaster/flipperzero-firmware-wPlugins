/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include <tiny_crypto/piv_card.h>
#if TC_PIV_NEEDS_CERTIFICATE_IDENTITY
#include "piv_certificate_identity_internal.h"
#include "piv_identifiers_internal.h"
#include "pki_budget_internal.h"
#include "pki_extensions_internal.h"
#include "pki_internal.h"
#include "pki_storage_internal.h"

TC_PIV_oid_profile tc_piv_certificate_oid_profile(TC_PIV_card_profile profile)
{
  switch (profile) {
  case TC_PIV_CARD:
    return TC_PIV_OIDS_ONLY;
  case TC_PIVI_CARD:
    return TC_PIV_OIDS_PIVI;
  case TC_CIV_CARD:
    return TC_PIV_OIDS_CIV;
  case TC_TWIC_LEGACY_CARD:
  case TC_TWIC_NEXGEN_CARD:
    return TC_PIV_OIDS_TWIC_COMPATIBLE;
  }
  return TC_PIV_OIDS_ONLY;
}

TC_TLV_result tc_piv_certificate_extensions_read(TC_bytes encoded, const TC_TLV_limits* limits,
                                                 tc_piv_certificate_extensions* out)
{
  static const uint8_t san[] = {0x55, 0x1d, 17};
  static const uint8_t key_usage[] = {0x55, 0x1d, 15};
  static const uint8_t eku[] = {0x55, 0x1d, 37};
  TC_TLV_reader reader;
  TC_X509_extension extension;
  tc_piv_certificate_extensions values = {0};
  TC_TLV_result status = tc_x509_extensions_init(&reader, encoded, limits);
  while (status == TC_TLV_OK &&
         (status = tc_x509_extension_next(&reader, &extension)) == TC_TLV_OK) {
    TC_bytes* field = NULL;
    if (tc_pki_equal(extension.oid, (TC_bytes){san, sizeof san}))
      field = &values.san;
    else if (tc_pki_equal(extension.oid, (TC_bytes){key_usage, sizeof key_usage}))
      field = &values.key_usage;
    else if (tc_pki_equal(extension.oid, (TC_bytes){eku, sizeof eku}))
      field = &values.extended_key_usage;
    if (!field)
      continue;
    if (field->data)
      return TC_TLV_INVALID;
    *field = extension.value;
  }
  if (status != TC_TLV_END)
    return status;
  *out = values;
  return TC_TLV_OK;
}

TC_TLV_result tc_piv_card_authentication_eku(TC_bytes encoded, TC_PIV_card_profile profile,
                                             const TC_TLV_limits* limits, TC_bytes* oids,
                                             size_t capacity, TC_bytes* out)
{
  if (!encoded.length)
    return TC_TLV_INVALID;
  size_t count = 0;
  TC_TLV_result status = tc_x509_extended_key_usage_read(encoded, limits, oids, capacity, &count);
  if (status != TC_TLV_OK)
    return status;
  const TC_PIV_oid_profile oids_profile = tc_piv_certificate_oid_profile(profile);
  TC_bytes purpose = {0};
  for (size_t i = 0; i < count; ++i) {
    if (TC_PIV_oid_identify(oids[i], oids_profile) != TC_PIV_OID_CARD_AUTHENTICATION)
      continue;
    if (purpose.length)
      return TC_TLV_INVALID;
    purpose = oids[i];
  }
  if (!purpose.length)
    return TC_TLV_INVALID;
  *out = purpose;
  return TC_TLV_OK;
}

TC_TLV_result tc_piv_certificate_identifiers_read(TC_bytes san, TC_PIV_card_profile profile,
                                                  int authentication, int twic_reader,
                                                  TC_bytes card_guid, const TC_TLV_limits* limits,
                                                  TC_TLV_frames frames, size_t* work,
                                                  TC_PIV_card_identifiers* out)
{
#if TC_PIV_NEEDS_TWIC_IDENTIFIERS
  if (twic_reader || profile == TC_TWIC_LEGACY_CARD || profile == TC_TWIC_NEXGEN_CARD) {
    if (authentication)
      return TC_TWIC_authentication_identifiers_read(san, card_guid, limits, frames, work, out);
    return TC_TWIC_card_identifiers_read(san, profile, limits, frames, work, out);
  }
#else
  (void)twic_reader;
#endif
  if (authentication)
    return tc_piv_authentication_identifiers_read_profile(san, profile, card_guid, limits, frames,
                                                          work, out);
  return TC_PIV_card_identifiers_read(san, profile, limits, frames, work, out);
}

#if TC_ENABLE_PIV_CERTIFICATE_IDENTITY
enum { PIV_AUTHENTICATION = 0x9a, CARD_AUTHENTICATION = 0x9e, CARD_GUID_BYTES = 16 };

static TC_TLV_result
certificate_identity_storage(const TC_PIV_certificate_identity_request* request,
                             const TC_TLV_limits* limits, const TC_X509_workspace* workspace,
                             size_t* work, TC_PIV_certificate_identity* out)
{
  TC_bytes writes[4];
  tc_pki_storage_plan plan;
  tc_pki_storage_plan_begin(&plan, writes, sizeof writes / sizeof *writes, *work);
  TC_PKI_PLAN_WRITE(&plan, work, 1);
  TC_PKI_PLAN_WRITE(&plan, out, 1);
  TC_PKI_PLAN_WRITE(&plan, workspace->frames.data, workspace->frames.capacity);
  TC_PKI_PLAN_WRITE(&plan, workspace->extension_oids, workspace->extension_capacity);
  tc_pki_storage_plan_seal(&plan);
  TC_PKI_PLAN_INPUT(&plan, request, 1);
  TC_PKI_PLAN_INPUT(&plan, limits, 1);
  TC_PKI_PLAN_INPUT(&plan, workspace, 1);
  tc_pki_storage_plan_input_span(&plan, request->certificate);
  tc_pki_storage_plan_input_span(&plan, request->card_guid);
  return tc_pki_storage_plan_finish(&plan, work);
}

TC_TLV_result TC_PIV_certificate_identity_read(const TC_PIV_certificate_identity_request* request,
                                               const TC_TLV_limits* limits,
                                               const TC_X509_workspace* workspace, size_t* work,
                                               TC_PIV_certificate_identity* out)
{
  if (!request || !limits || !workspace || !work || !out || !request->certificate.data ||
      !request->certificate.length ||
      (request->key_reference != PIV_AUTHENTICATION &&
       request->key_reference != CARD_AUTHENTICATION) ||
      (request->key_reference == PIV_AUTHENTICATION
           ? !request->card_guid.data || request->card_guid.length != CARD_GUID_BYTES
           : request->card_guid.length != 0))
    return TC_TLV_ARGUMENT;
  switch (request->profile) {
  case TC_PIV_CARD:
  case TC_PIVI_CARD:
  case TC_CIV_CARD:
    break;
#if TC_PIV_NEEDS_TWIC_IDENTIFIERS
  case TC_TWIC_LEGACY_CARD:
  case TC_TWIC_NEXGEN_CARD:
    break;
#endif
  default:
    return TC_TLV_ARGUMENT;
  }
  TC_TLV_result status = certificate_identity_storage(request, limits, workspace, work, out);
  if (status != TC_TLV_OK)
    return status;
  if (request->certificate.length > *work / 2)
    return TC_TLV_LIMIT;
  *work -= request->certificate.length * 2;
  TC_X509_certificate certificate;
  status = tc_x509_read(request->certificate, limits, workspace, &certificate);
  if (status != TC_TLV_OK)
    return status;
  tc_piv_certificate_extensions fields;
  status = tc_piv_certificate_extensions_read(certificate.extensions, limits, &fields);
  if (status != TC_TLV_OK)
    return status;
  if (!fields.san.length || !fields.key_usage.length)
    return TC_TLV_INVALID;
  uint16_t usage;
  status = tc_x509_key_usage_read(fields.key_usage, limits, &usage);
  if (status != TC_TLV_OK)
    return status;
  if (!(usage & TC_KEY_USAGE_DIGITAL_SIGNATURE))
    return TC_TLV_INVALID;
  TC_PIV_certificate_identity identity = {0};
  if (request->key_reference == CARD_AUTHENTICATION) {
    status = tc_piv_card_authentication_eku(
        fields.extended_key_usage, request->profile, limits, workspace->extension_oids,
        workspace->extension_capacity, &identity.extended_key_usage);
    if (status != TC_TLV_OK)
      return status;
  }
  status = tc_piv_certificate_identifiers_read(
      fields.san, request->profile, request->key_reference == PIV_AUTHENTICATION, 0,
      request->card_guid, limits, workspace->frames, work, &identity.identifiers);
  if (status != TC_TLV_OK)
    return status;
  identity.not_after = certificate.not_after;
  identity.required_key_usage = TC_KEY_USAGE_DIGITAL_SIGNATURE;
  *out = identity;
  return TC_TLV_OK;
}
#endif
#endif
