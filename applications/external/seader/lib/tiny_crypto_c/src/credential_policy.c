/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Content-signer and card-profile policy shared by the PIV, PIV-I, CIV, and
 * TWIC credential validators. These helpers turn the card profile and signer
 * into path options: the profile content-signing EKU, PIV policy .39, PIV-I
 * policy .20 or .47, caller-selected CIV path policies, and the card-expiration
 * bound on the signer. TWIC accepts its PIV/TWIC OID pairs from Part 2
 * section 6. Signature and path checks run afterwards in the validators. */
#include <string.h>
#include <tiny_crypto/credential.h>
#include <tiny_crypto/piv_biometric.h>
#include <tiny_crypto/piv_cms.h>

#if TC_ENABLE_CREDENTIAL || TC_ENABLE_PIV_CHUID_AUTHENTICATION ||                                  \
    TC_ENABLE_PIV_CVC_SIGNER_AUTHENTICATION
#include "pki_internal.h"
#include "der_internal.h"
#include "x509_time_internal.h"
#include "internal.h"
#include "pki_budget_internal.h"
#include "pki_extensions_internal.h"
#include "pki_source_internal.h"
#include "piv_oid_internal.h"
#include "validation_internal.h"
#include "cms_internal.h"
#include "credential_policy_internal.h"
#include "piv_chuid_authentication_internal.h"
#include "piv_cvc_signer_internal.h"
#include "piv_identifiers_internal.h"
#include "credential_text_internal.h"

/* What one pass over the signer's extensions looks for and found. */
typedef struct {
  /* Certificate policies the signer must assert at least one of, or NULL. */
  const TC_bytes* required_policies;
  size_t required_policy_count;
  int policy_found;
  int explicit_policy;
  int twic;
  /* Set when the path purpose comes from the signer's content-signing EKU. */
  int find_purpose;
  TC_PIV_oid_profile purpose_oids;
  TC_bytes purpose;
} signer_extensions;

static TC_TLV_result signer_policies_scan(TC_bytes value, signer_extensions* scan,
                                          const TC_TLV_limits* limits,
                                          const TC_X509_path_workspace* storage, size_t* work)
{
  TC_X509_policy_reader policies;
  TC_X509_policy policy;
  if (tc_pki_work_charge(work, value.length) != TC_TLV_OK)
    return TC_TLV_LIMIT;
  TC_TLV_result status =
      tc_x509_policies_init(&policies, value, limits, storage->oids, storage->oid_capacity);
  if (status != TC_TLV_OK)
    return status;
  while ((status = tc_x509_policy_next(&policies, &policy)) == TC_TLV_OK)
    for (size_t i = 0; i < scan->required_policy_count; ++i)
      if (tc_pki_equal(policy.oid, scan->required_policies[i]))
        scan->policy_found = 1;
  return status == TC_TLV_END ? TC_TLV_OK : status;
}

static TC_TLV_result signer_purpose_scan(TC_bytes value, signer_extensions* scan,
                                         const TC_TLV_limits* limits,
                                         const TC_X509_path_workspace* storage, size_t* work)
{
  size_t count;
  if (tc_pki_work_charge(work, value.length) != TC_TLV_OK)
    return TC_TLV_LIMIT;
  TC_TLV_result status =
      tc_x509_extended_key_usage_read(value, limits, storage->oids, storage->oid_capacity, &count);
  if (status != TC_TLV_OK)
    return status;
  /* The span borrows certificate bytes, so later scans may reuse the OID slots. */
  for (size_t i = 0; i < count && !scan->purpose.length; ++i)
    if (tc_piv_oid_identify(storage->oids[i], scan->purpose_oids) == TC_PIV_OID_CONTENT_SIGNING)
      scan->purpose = storage->oids[i];
  return TC_TLV_OK;
}

/* Walk the signer's extensions once for certificatePolicies and EKU. */
static TC_TLV_result signer_extensions_scan(const TC_X509_certificate* signer,
                                            signer_extensions* scan, const TC_TLV_limits* limits,
                                            const TC_X509_path_workspace* storage, size_t* work)
{
  TC_TLV_reader reader;
  TC_X509_extension extension;
  TC_TLV_result status = tc_pki_extensions_init(&reader, signer, limits, work);
  if (status != TC_TLV_OK)
    return status;
  while ((status = tc_pki_extension_next(&reader, work, &extension)) == TC_TLV_OK) {
    const unsigned id = tc_pki_extension_id(&extension);
    if (id == TC_PKI_EXT_CERTIFICATE_POLICIES && scan->required_policy_count)
      status = signer_policies_scan(extension.value, scan, limits, storage, work);
    else if (id == TC_PKI_EXT_EXTENDED_KEY_USAGE && scan->find_purpose)
      status = signer_purpose_scan(extension.value, scan, limits, storage, work);
    if (status != TC_TLV_OK)
      return status;
  }
  return status == TC_TLV_END ? TC_TLV_OK : status;
}

TC_TLV_result tc_credential_signer_read(TC_bytes certificate, const TC_TLV_limits* limits,
                                        const TC_X509_path_workspace* storage, size_t* work,
                                        TC_X509_certificate* out)
{
  TC_X509_workspace parser = {storage->frames, storage->oids, storage->oid_capacity};
  if (tc_pki_work_charge(work, certificate.length) != TC_TLV_OK)
    return TC_TLV_LIMIT;
  return tc_x509_read(certificate, limits, &parser, out);
}

static int credential_twic_profile(TC_PIV_card_profile profile)
{
#if TC_PIV_HAS_TWIC_SIGNER_OIDS
  return profile == TC_TWIC_LEGACY_CARD || profile == TC_TWIC_NEXGEN_CARD;
#else
  (void)profile;
  return 0;
#endif
}

/* For PIV and PIV-I, the same effective policy set must constrain the
 * signer and its PKIX path. The registered sets contain at most two OIDs. */
static TC_TLV_result prepare_signer_policy(TC_PIV_card_profile profile,
                                           TC_PIV_oid_profile purpose_oids,
                                           const TC_X509_path_options* path,
                                           signer_extensions* scan, size_t* work)
{
  scan->twic = credential_twic_profile(profile);
  /* TWIC signers may carry either content-signing OID (TWIC Part 2 section 6),
   * so their own EKU selects the purpose. */
  scan->find_purpose = scan->twic || !path->purpose.length;
  scan->purpose_oids = purpose_oids;
  const TC_bytes* required = NULL;
  size_t required_count = 0;
  if (profile == TC_PIV_CARD) {
    /* id-fpki-common-piv-contentSigning, Common Policy section 1.2. */
    required = tc_piv_content_signing_policy_oid();
    required_count = 1;
  } else if (profile == TC_PIVI_CARD) {
    /* FBCA (.20) or Common Policy (.47) content-signing policy. */
    required = tc_pivi_content_signing_policy_oids(&required_count);
  } else if (profile != TC_CIV_CARD) {
    return TC_TLV_OK;
  }

  const size_t count = path->initial_policy_count;
  if (count > path->parsing.max_elements || count > SIZE_MAX / sizeof *path->initial_policies)
    return TC_TLV_LIMIT;
  if (!tc_internal_span_valid(path->initial_policies, count * sizeof *path->initial_policies))
    return TC_TLV_ARGUMENT;

  /* RFC 5280 section 6.1.1 treats anyPolicy as an unrestricted initial set. */
  static const uint8_t any[] = {0x55, 0x1d, TC_PKI_EXT_CERTIFICATE_POLICIES, 0};
  int unrestricted = count == 0;
  int first = 0, second = 0;
  for (size_t i = 0; i < count; ++i) {
    const TC_bytes oid = path->initial_policies[i];
    if (!tc_internal_span_valid(oid.data, oid.length) || !oid.length)
      return TC_TLV_ARGUMENT;
    if (tc_pki_work_charge(work, 1) != TC_TLV_OK ||
        tc_pki_work_charge(work, oid.length) != TC_TLV_OK)
      return TC_TLV_LIMIT;
    if (tc_der_oid_contents(oid) != TC_TLV_OK)
      return TC_TLV_ARGUMENT;
    if (tc_pki_equal(oid, (TC_bytes){any, sizeof any}))
      unrestricted = 1;
    if (required_count && tc_pki_equal(oid, required[0]))
      first = 1;
    if (required_count == 2 && tc_pki_equal(oid, required[1]))
      second = 1;
  }

  if (!required_count) {
    /* CIV policy mappings and anyPolicy are processed by PKIX validation. */
    scan->explicit_policy = !unrestricted;
  } else {
    if (unrestricted) {
      first = 1;
      second = required_count == 2;
    }
    if (!first && !second)
      return TC_TLV_INVALID;
    scan->required_policies = required + !first;
    scan->required_policy_count = (size_t)first + (size_t)second;
    scan->explicit_policy = 1;
  }
  return TC_TLV_OK;
}

static TC_TLV_result check_signer_policy(const TC_X509_certificate* signer,
                                         const TC_X509_time* card_expiration,
                                         TC_X509_path_options* policy,
                                         const TC_X509_path_workspace* storage,
                                         signer_extensions* scan, size_t* work)
{
  TC_TLV_result status = signer_extensions_scan(signer, scan, &policy->parsing, storage, work);
  if (status != TC_TLV_OK)
    return status;
  if ((scan->find_purpose && !scan->purpose.length) ||
      (scan->required_policy_count && !scan->policy_found))
    return TC_TLV_INVALID;
  if (!scan->twic && card_expiration) {
    int order;
    status = tc_x509_time_compare(&signer->not_after, card_expiration, &order);
    if (status != TC_TLV_OK)
      return status;
    if (order < 0)
      return TC_TLV_INVALID;
  }
  if (scan->find_purpose)
    policy->purpose = scan->purpose;
  if (scan->required_policy_count) {
    policy->initial_policies = scan->required_policies;
    policy->initial_policy_count = scan->required_policy_count;
  }
  if (scan->explicit_policy)
    policy->flags |= TC_X509_PATH_REQUIRE_EXPLICIT_POLICY;
  policy->key_usage |= TC_KEY_USAGE_DIGITAL_SIGNATURE;
  policy->flags |= TC_X509_PATH_REQUIRE_KEY_USAGE | TC_X509_PATH_REQUIRE_EXTENDED_KEY_USAGE |
                   TC_X509_PATH_INHIBIT_ANY_PURPOSE;
  return TC_TLV_OK;
}

TC_TLV_result tc_credential_signer_policy(const TC_X509_certificate* signer,
                                          TC_PIV_card_profile profile,
                                          TC_PIV_oid_profile purpose_oids,
                                          const TC_X509_time* card_expiration,
                                          TC_X509_path_options* policy,
                                          const TC_X509_path_workspace* storage, size_t* work)
{
  signer_extensions scan = {0};
  TC_TLV_result status = prepare_signer_policy(profile, purpose_oids, policy, &scan, work);
  return status == TC_TLV_OK
             ? check_signer_policy(signer, card_expiration, policy, storage, &scan, work)
             : status;
}

#if TC_ENABLE_CREDENTIAL || TC_ENABLE_PIV_CHUID_AUTHENTICATION
TC_TLV_result tc_credential_chuid_expiration_check(TC_bytes expiration, const TC_X509_time* at,
                                                   int* valid)
{
  if (!at || !valid || !expiration.data || expiration.length != 8)
    return TC_TLV_ARGUMENT;
  unsigned year, month, day;
  if (!tc_credential_yyyymmdd(expiration.data, expiration.length, &year, &month, &day))
    return TC_TLV_INVALID;
  /* The card remains valid through the last second of its expiration day. */
  const TC_X509_time expires = {year, (uint8_t)month, (uint8_t)day, 23, 59, 59};
  int order;
  TC_TLV_result result = tc_x509_time_compare(at, &expires, &order);
  if (result == TC_TLV_OK)
    *valid = order <= 0;
  return result;
}

#endif

static int credential_profile(TC_PIV_card_profile profile, TC_bytes purpose,
                              TC_PIV_oid_profile* oids)
{
  if (profile == TC_PIV_CARD)
    *oids = TC_PIV_OIDS_ONLY;
  else if (profile == TC_PIVI_CARD)
    *oids = TC_PIV_OIDS_PIVI;
  else if (profile == TC_CIV_CARD)
    *oids = TC_PIV_OIDS_CIV;
  else if (credential_twic_profile(profile))
    *oids = TC_PIV_OIDS_TWIC_COMPATIBLE;
  else
    return 0;
  return (!purpose.data && !purpose.length) ||
         tc_piv_oid_identify(purpose, *oids) == TC_PIV_OID_CONTENT_SIGNING;
}

#if TC_ENABLE_CREDENTIAL
int tc_credential_profile(TC_PIV_card_profile profile, const TC_validation_options* options,
                          TC_PIV_oid_profile* oids)
{
  return options && oids && credential_profile(profile, options->certificate.purpose, oids);
}
#endif

#if TC_ENABLE_CREDENTIAL || TC_ENABLE_PIV_CHUID_AUTHENTICATION
TC_TLV_result tc_piv_chuid_binding(TC_bytes expiration, TC_bytes fascn, TC_bytes guid,
                                   const TC_PIV_card_identifiers* card, const TC_X509_time* at,
                                   int allow_missing_uuid, size_t* work)
{
  int current = 0, matched = 0;
  TC_TLV_result status = tc_credential_chuid_expiration_check(expiration, at, &current);
  if (status == TC_TLV_OK && !current)
    return TC_TLV_INVALID;
  if (status == TC_TLV_OK)
    status = tc_piv_identifiers_match(card, fascn, guid, allow_missing_uuid, work, &matched);
  return status == TC_TLV_OK && !matched ? TC_TLV_INVALID : status;
}

#endif

#if TC_ENABLE_CREDENTIAL || TC_PIV_ENABLE_BIOMETRIC_EMBEDDED_SIGNER
/* SP 800-76-2 section 9.3: a biometric signed with the CHUID key omits the
 * certificate, so an embedded certificate must carry a different key. Returns
 * INVALID for the same RSA modulus and exponent or the same EC curve and x
 * coordinate with the same y parity. */
TC_TLV_result tc_piv_biometric_signer_distinct(const TC_X509_public_key* embedded,
                                               const TC_X509_public_key* chuid, size_t* work)
{
  const TC_X509_public_key* keys[2] = {embedded, chuid};
  TC_bytes parts[2][2];
  uint8_t parity[2] = {0, 0};
  for (size_t i = 0; i < 2; ++i) {
    const TC_X509_public_key* key = keys[i];
    if (key->type == TC_KEY_RSA || key->type == TC_KEY_RSA_PSS) {
      parts[i][0] = key->modulus;
      parts[i][1] = key->exponent;
    } else if (key->type == TC_KEY_EC) {
      if (!key->bits)
        return TC_TLV_UNSUPPORTED;
      const TC_bytes point = key->key;
      parity[i] = (point.data[0] == 4 ? point.data[point.length - 1] : point.data[0]) & 1u;
      parts[i][0] = key->curve_oid;
      parts[i][1] = (TC_bytes){point.data + 1, (key->bits + 7u) / 8u};
    } else
      return TC_TLV_UNSUPPORTED;
  }
  if ((keys[0]->type == TC_KEY_EC) != (keys[1]->type == TC_KEY_EC) || parity[0] != parity[1])
    return TC_TLV_OK;
  for (size_t i = 0; i < 2; ++i) {
    if (parts[0][i].length != parts[1][i].length)
      return TC_TLV_OK;
    if (tc_pki_work_charge(work, parts[0][i].length) != TC_TLV_OK)
      return TC_TLV_LIMIT;
    if (memcmp(parts[0][i].data, parts[1][i].data, parts[0][i].length))
      return TC_TLV_OK;
  }
  return TC_TLV_INVALID;
}
#endif

#if TC_ENABLE_PIV_CHUID_AUTHENTICATION || TC_ENABLE_PIV_CVC_SIGNER_AUTHENTICATION
static TC_TLV_result apply_content_signer_policy(TC_bytes signer,
#if TC_PIV_ENABLE_BIOMETRIC_EMBEDDED_SIGNER
                                                 TC_bytes excluded_signer,
#endif
                                                 TC_PIV_card_profile profile,
                                                 const TC_X509_time* card_expiration,
                                                 TC_X509_path_options* path,
                                                 const TC_X509_path_workspace* workspace,
                                                 size_t* work, TC_X509_certificate* parsed)
{
  TC_PIV_oid_profile oids;
  if (!path || !workspace || !work)
    return TC_TLV_ARGUMENT;
  const TC_bytes purpose = path->purpose.length ? path->purpose : (TC_bytes){NULL, 0};
  if (!credential_profile(profile, purpose, &oids))
    return TC_TLV_ARGUMENT;
  TC_X509_path_options checked = *path;
  signer_extensions scan = {0};
  TC_TLV_result status = prepare_signer_policy(profile, oids, &checked, &scan, work);
  if (status != TC_TLV_OK)
    return status;
  TC_X509_certificate certificate;
  status = tc_credential_signer_read(signer, &checked.parsing, workspace, work, &certificate);
#if TC_PIV_ENABLE_BIOMETRIC_EMBEDDED_SIGNER
  if (status == TC_TLV_OK && excluded_signer.length) {
    TC_X509_certificate excluded;
    status =
        tc_credential_signer_read(excluded_signer, &checked.parsing, workspace, work, &excluded);
    if (status == TC_TLV_OK)
      status =
          tc_piv_biometric_signer_distinct(&certificate.public_key, &excluded.public_key, work);
  }
#endif
  if (status == TC_TLV_OK)
    status = check_signer_policy(&certificate, card_expiration, &checked, workspace, &scan, work);
  if (status != TC_TLV_OK)
    return status;
  /* The native TWIC default selects the first alias in the certificate.
   * An explicit caller purpose remains the exact OID required by the path. */
  if (purpose.length)
    checked.purpose = purpose;
  if (parsed)
    *parsed = certificate;
  *path = checked;
  return TC_TLV_OK;
}

#if TC_ENABLE_PIV_CHUID_AUTHENTICATION
TC_TLV_result tc_piv_apply_content_signer_policy(TC_bytes signer, TC_PIV_card_profile profile,
                                                 const TC_X509_time* card_expiration,
                                                 TC_X509_path_options* path,
                                                 const TC_X509_path_workspace* workspace,
                                                 size_t* work)
{
  if (!card_expiration)
    return TC_TLV_ARGUMENT;
  return apply_content_signer_policy(signer,
#if TC_PIV_ENABLE_BIOMETRIC_EMBEDDED_SIGNER
                                     (TC_bytes){NULL, 0},
#endif
                                     profile, card_expiration, path, workspace, work, NULL);
}
#endif

#if TC_PIV_ENABLE_BIOMETRIC_EMBEDDED_SIGNER
TC_TLV_result tc_piv_apply_distinct_biometric_signer_policy(TC_bytes signer, TC_bytes chuid_signer,
                                                            TC_PIV_card_profile profile,
                                                            const TC_X509_time* card_expiration,
                                                            TC_X509_path_options* path,
                                                            const TC_X509_path_workspace* workspace,
                                                            size_t* work)
{
  if (!chuid_signer.data || !chuid_signer.length || !card_expiration)
    return TC_TLV_ARGUMENT;
  return apply_content_signer_policy(signer, chuid_signer, profile, card_expiration, path,
                                     workspace, work, NULL);
}
#endif

#if TC_ENABLE_PIV_CVC_SIGNER_AUTHENTICATION
TC_TLV_result tc_piv_cvc_signer_policy(TC_bytes signer, TC_PIV_card_profile profile,
                                       TC_X509_path_options* path,
                                       const TC_X509_path_workspace* workspace, size_t* work,
                                       TC_X509_certificate* parsed)
{
  if (!parsed ||
      (path && (path->flags & TC_X509_PATH_REQUIRE_EXTENDED_KEY_USAGE) && !path->purpose.length))
    return TC_TLV_ARGUMENT;
  return apply_content_signer_policy(signer,
#if TC_PIV_ENABLE_BIOMETRIC_EMBEDDED_SIGNER
                                     (TC_bytes){NULL, 0},
#endif
                                     profile, NULL, path, workspace, work, parsed);
}
#endif
#endif
#endif
