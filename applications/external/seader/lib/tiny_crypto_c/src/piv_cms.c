/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include <tiny_crypto/piv_cms.h>
#if TC_PIV_NEEDS_CMS
#include "pki_reader_internal.h"
#include "tlv_internal.h"
#include "pki_tree_internal.h"
#include "pki_octets_internal.h"
#include "cms_base_internal.h"
#include "piv_oid_internal.h"

#include "piv_cms_internal.h"
#include "twic_profile_internal.h"

int tc_piv_digest_allowed(TC_PIV_card_profile profile, TC_hash_algorithm hash)
{
  /* TWIC Part 2 v11 sections 3.3.4 and 4.3. */
  if (!tc_twic_card_profile(profile))
    return 1;
  return hash == TC_HASH_SHA256 || (profile == TC_TWIC_LEGACY_CARD && hash == TC_HASH_SHA1) ||
         (profile == TC_TWIC_NEXGEN_CARD && hash == TC_HASH_SHA384);
}

#if TC_ENABLE_TWIC
static int digest_oid_matches(TC_bytes oid, TC_hash_algorithm hash)
{
  tc_hash_info info;
  return tc_hash_info_get(hash, &info) && tc_pki_equal(oid, info.oid);
}
#endif

int tc_piv_digest_oid_allowed(TC_PIV_card_profile profile, TC_bytes oid)
{
#if TC_ENABLE_TWIC
  if (tc_twic_card_profile(profile)) {
    if (!oid.data)
      return 0;
    if (digest_oid_matches(oid, TC_HASH_SHA256))
      return tc_piv_digest_allowed(profile, TC_HASH_SHA256);
    if (digest_oid_matches(oid, TC_HASH_SHA384))
      return tc_piv_digest_allowed(profile, TC_HASH_SHA384);
    return tc_piv_digest_allowed(profile, TC_HASH_SHA1) && digest_oid_matches(oid, TC_HASH_SHA1);
  }
#else
  (void)profile;
  (void)oid;
#endif
  return 1;
}

static int cms_kind_valid(TC_PIV_CMS_kind kind)
{
  return kind == TC_PIV_CMS_CHUID || kind == TC_PIV_CMS_BIOMETRIC ||
         kind == TC_PIV_CMS_BIOMETRIC_FIPS201_1 || kind == TC_PIV_CMS_SECURITY;
}

static int cms_kind_enabled(TC_PIV_CMS_kind kind)
{
#if TC_ENABLE_PIV_OBJECTS
  (void)kind;
  return 1;
#else
  return (TC_PIV_ENABLE_CMS_CHUID && kind == TC_PIV_CMS_CHUID) ||
         (TC_PIV_ENABLE_CMS_SECURITY && kind == TC_PIV_CMS_SECURITY) ||
         (TC_PIV_ENABLE_CMS_BIOMETRIC &&
          (kind == TC_PIV_CMS_BIOMETRIC || kind == TC_PIV_CMS_BIOMETRIC_FIPS201_1));
#endif
}

static int cms_identifiers_present(TC_PIV_CMS_kind kind, TC_bytes fascn, TC_bytes uuid)
{
  return kind == TC_PIV_CMS_CHUID || kind == TC_PIV_CMS_SECURITY ||
         (fascn.data && (kind == TC_PIV_CMS_BIOMETRIC_FIPS201_1 || uuid.data));
}

TC_TLV_result TC_PIV_CMS_read(TC_bytes encoded, TC_PIV_CMS_kind kind,
                              const TC_CMS_verification_policy* policy, const TC_TLV_limits* limits,
                              TC_TLV_frames frames, size_t* work, TC_PIV_CMS_object* out)
{
  TC_PIV_CMS_object parsed = {0};
  TC_TLV_reader reader;
  TC_TLV_element element;
  TC_TLV_result result;
  if (!cms_kind_valid(kind) || !policy)
    return TC_TLV_ARGUMENT;
  if (!cms_kind_enabled(kind))
    return TC_TLV_UNSUPPORTED;
  const TC_CMS_verification_policy selected = *policy;
  const TC_TLV_profile envelope = tc_cms_envelope_profile(selected);
  if (!TC_PIV_CMS_NEEDS_TWIC_OIDS && selected.attribute_oids == TC_CMS_ATTRIBUTE_OIDS_PIV_TWIC)
    return TC_TLV_UNSUPPORTED;
  if (!tc_cms_verification_policy_valid(selected) ||
      selected.attribute_oids == TC_CMS_ATTRIBUTE_OIDS_CMS)
    return TC_TLV_ARGUMENT;
  if (!TC_TLV_ENABLE_BER &&
      (envelope == TC_TLV_BER || selected.attributes == TC_CMS_ATTRIBUTES_BER_DEFINITE_ORDER))
    return TC_TLV_UNSUPPORTED;
  result = tc_pki_reader_storage(encoded, limits, frames, work, out, sizeof *out);
  if (result != TC_TLV_OK)
    return result;
  const tc_pki_tree_workspace tree = {frames.data, frames.capacity, work};
  result = tc_cms_signed_data_read(encoded, envelope, limits, frames, work, &parsed.envelope);
  if (result != TC_TLV_OK)
    return result;
  const int security = kind == TC_PIV_CMS_SECURITY;
  if (parsed.envelope.version != 3 || parsed.envelope.has_content != security ||
      parsed.envelope.revocations.data)
    return TC_TLV_INVALID;
  if (security) {
    /* PIV id-icao-ldsSecurityObject, SP 800-85B AS06.04.06. */
    static const uint8_t lds_type[] = {0x2b, 0x1b, 1, 1, 1};
    if (!tc_pki_equal(parsed.envelope.content_type, (TC_bytes){lds_type, sizeof lds_type}) ||
        parsed.envelope.certificates.data)
      return TC_TLV_INVALID;
  } else {
    const TC_PIV_oid content = tc_piv_shared_oid_identify(parsed.envelope.content_type);
    if (content !=
        (kind == TC_PIV_CMS_CHUID ? TC_PIV_OID_CHUID_CONTENT : TC_PIV_OID_BIOMETRIC_CONTENT))
      return TC_TLV_INVALID;
  }
  if (parsed.envelope.certificates.data) {
    result = tc_pki_tree_open(parsed.envelope.certificates, 0xa0, envelope, limits, &tree, &reader);
    if (result != TC_TLV_OK)
      return result;
    result = tc_pki_tree_field(&reader, TC_ASN1_SEQUENCE, &tree, &element);
    if (result != TC_TLV_OK)
      return result;
    parsed.certificate = element.encoded;
    result = tc_pki_tree_next(&reader, &tree, &element);
    if (result != TC_TLV_END)
      return result == TC_TLV_OK ? TC_TLV_INVALID : result;
  } else if (kind == TC_PIV_CMS_CHUID)
    return TC_TLV_INVALID;
  result = tc_pki_tree_open(parsed.envelope.signers, TC_ASN1_SET, envelope, limits, &tree, &reader);
  if (result != TC_TLV_OK)
    return result;
  result = tc_pki_tree_field(&reader, TC_ASN1_SEQUENCE, &tree, &element);
  if (result != TC_TLV_OK)
    return result == TC_TLV_END ? TC_TLV_INVALID : result;
  if (!tc_pki_end(&reader))
    return TC_TLV_INVALID;
  result = tc_cms_signer_info_read(element.encoded, envelope, limits, frames, work, &parsed.signer);
  if (result != TC_TLV_OK)
    return result;
  if (!security && parsed.signer.version != 1)
    return TC_TLV_INVALID;
  result = tc_cms_signed_attributes_read(parsed.signer.signed_attributes, selected, limits, frames,
                                         work, &parsed.attributes);
  if (result != TC_TLV_OK)
    return result;
  result = tc_cms_digest_algorithms_profile(parsed.envelope.digest_algorithms, envelope,
                                            &parsed.signer.digest_algorithm, limits, &tree, NULL);
  if (result != TC_TLV_OK)
    return result;
  if ((!security && !parsed.attributes.signer_name.data) ||
      !tc_pki_equal(parsed.attributes.content_type, parsed.envelope.content_type))
    return TC_TLV_INVALID;
  if (!cms_identifiers_present(kind, parsed.attributes.fascn_octets,
                               parsed.attributes.entry_uuid_octets))
    return TC_TLV_INVALID;
  *out = parsed;
  return TC_TLV_OK;
}

#if TC_ENABLE_PIV_OBJECTS || TC_PIV_ENABLE_CMS_CHUID || TC_PIV_ENABLE_CMS_BIOMETRIC
TC_TLV_result TC_PIV_CMS_identifiers_match(const TC_PIV_CMS_object* object, TC_PIV_CMS_kind kind,
                                           TC_bytes fascn, TC_bytes uuid,
                                           const TC_TLV_limits* limits, TC_TLV_frames frames,
                                           size_t* work, int* matched)
{
  enum { FASCN_BYTES = 25, UUID_BYTES = 16 };
  TC_bytes writes[3];
  tc_pki_storage_plan plan;
  int fascn_matches = 1, uuid_matches = 1;
  TC_TLV_result result;
  if (!object || !limits || !work || !matched || !fascn.data || !uuid.data ||
      !cms_kind_valid(kind) || fascn.length != FASCN_BYTES || uuid.length != UUID_BYTES)
    return TC_TLV_ARGUMENT;
  if (!cms_kind_enabled(kind))
    return TC_TLV_UNSUPPORTED;
  const TC_bytes fascn_octets = object->attributes.fascn_octets;
  const TC_bytes uuid_octets = object->attributes.entry_uuid_octets;
  const TC_bytes fields[] = {fascn, uuid, fascn_octets, uuid_octets, object->envelope.encoded};
  tc_pki_storage_plan_begin(&plan, writes, 3, SIZE_MAX);
  TC_PKI_PLAN_WRITE(&plan, frames.data, frames.capacity);
  TC_PKI_PLAN_WRITE(&plan, work, 1);
  TC_PKI_PLAN_WRITE(&plan, matched, 1);
  tc_pki_storage_plan_seal(&plan);
  TC_PKI_PLAN_INPUT(&plan, object, 1);
  TC_PKI_PLAN_INPUT(&plan, limits, 1);
  tc_pki_storage_plan_input_spans(&plan, fields, sizeof fields / sizeof *fields);
  result = tc_pki_storage_plan_finish(&plan, NULL);
  if (result != TC_TLV_OK)
    return result;
  if (!cms_identifiers_present(kind, fascn_octets, uuid_octets))
    return TC_TLV_INVALID;
  result = tc_pki_work_charge(work, tc_pki_storage_plan_used(&plan));
  if (result != TC_TLV_OK)
    return result;
  const TC_TLV_profile attributes = TC_TLV_ENABLE_BER ? TC_TLV_BER : TC_TLV_DER;
  if (fascn_octets.data) {
    result = tc_pki_octets_equal(fascn_octets, 4, fascn, attributes, limits,
                                 &(tc_pki_tree_workspace){frames.data, frames.capacity, work},
                                 &fascn_matches);
    if (result != TC_TLV_OK)
      return result;
  }
  if (uuid_octets.data) {
    result = tc_pki_octets_equal(uuid_octets, 4, uuid, attributes, limits,
                                 &(tc_pki_tree_workspace){frames.data, frames.capacity, work},
                                 &uuid_matches);
    if (result != TC_TLV_OK)
      return result;
  }
  *matched = fascn_matches && uuid_matches;
  return TC_TLV_OK;
}
#endif
#endif
