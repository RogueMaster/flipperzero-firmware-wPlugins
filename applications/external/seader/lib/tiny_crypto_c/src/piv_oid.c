/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * PIV, PIV-I, and CIV object identifiers from FIPS 201-3 Tables B-1 and B-2,
 * Federal PKI Common Policy v2.13 section 1.2, FPKI PIV-I Certificate and CRL
 * Profiles v1.3, TWIC Part 2 v5/v11 section 6, and CertiPath Object Identifiers
 * Arc v4.0. See piv_oid_rows_internal.h for the paired suffixes. */
#include "piv_oid_internal.h"
#include "twic_oid_internal.h"
#if TC_ENABLE_PIV_OIDS || TC_CMS_NEEDS_ATTRIBUTES || TC_ENABLE_PIV_CVC_SIGNER_AUTHENTICATION
#include "piv_oid_rows_internal.h"

/* 2.16.840.1.101.3 */
static const uint8_t piv_root[] = {0x60, 0x86, 0x48, 1, 0x65, 3};

/* SP 800-73 CMS, SAN, and CardAuth EKU OIDs shared across PIV, PIV-I, and CIV. */
static const oid_row shared_piv_oids[] = {
    {TC_PIV_OID_CHUID_CONTENT, 2, {6, 1, 0, 0}},
    {TC_PIV_OID_BIOMETRIC_CONTENT, 2, {6, 2, 0, 0}},
    {TC_PIV_OID_SIGNER_NAME, 2, {6, 5, 0, 0}},
    TC_OID_FASCN_ROW,
    TC_OID_CARD_AUTH_ROW,
};

#if TC_CMS_NEEDS_ATTRIBUTES
TC_PIV_oid tc_piv_shared_oid_identify(TC_bytes oid)
{
  if (oid.length <= sizeof piv_root || memcmp(oid.data, piv_root, sizeof piv_root))
    return TC_PIV_OID_UNKNOWN;
  return tc_piv_match_rows(oid.data + sizeof piv_root, oid.length - sizeof piv_root,
                           shared_piv_oids, sizeof shared_piv_oids / sizeof *shared_piv_oids);
}
#endif

#if TC_ENABLE_PIV_OIDS || TC_ENABLE_PIV_CVC_SIGNER_AUTHENTICATION
/* 1.3.6.1.4.1.24019 (CertiPath, LLC) */
static const uint8_t civ_root[] = {0x2b, 6, 1, 4, 1, 0x81, 0xbb, 0x53};

/* FPKI CITE Appendix A, Federal Bridge and Federal Common Policy tables.
 * Only certificate policies switch namespaces. Keep their exact DER contents
 * for both classification and path validation. */
#if TC_PIV_CITE_TEST_OIDS
#define FPKI_POLICY(production, cite) 2, 1, 48, cite
#else
#define FPKI_POLICY TC_OID_PRODUCTION_POLICY
#endif
#define PIV_SIGNING_POLICY FPKI_POLICY(39, 86)
#define PIVI_BRIDGE_SIGNING_POLICY FPKI_POLICY(20, 80)
#define PIVI_COMMON_SIGNING_POLICY FPKI_POLICY(47, 85)

/* Federal PIV policies, EKU, and NACI extension under piv_root. */
static const oid_row piv_only_oids[] = {
    TC_OID_COMMON_ROW(FPKI_POLICY),
    TC_OID_DEVICES_ROW(FPKI_POLICY),
    TC_OID_AUTH_ROW(FPKI_POLICY),
    TC_OID_CARD_POLICY_ROW(FPKI_POLICY),
    {TC_PIV_OID_POLICY_CONTENT_SIGNING, 4, {PIV_SIGNING_POLICY}},
    TC_OID_SIGNING_ROW,
    TC_OID_BACKGROUND_ROW,
};

/* PIV-I policies (FBCA .18/.19/.20 and Common Policy .45/.46/.47) and
 * id-fpki-pivi-content-signing EKU (3.8.7) under piv_root. */
static const oid_row pivi_oids[] = {
    {TC_PIV_OID_POLICY_AUTHENTICATION, 4, {FPKI_POLICY(18, 78)}},
    {TC_PIV_OID_POLICY_CARD_AUTHENTICATION, 4, {FPKI_POLICY(19, 79)}},
    {TC_PIV_OID_POLICY_CONTENT_SIGNING, 4, {PIVI_BRIDGE_SIGNING_POLICY}},
    {TC_PIV_OID_POLICY_AUTHENTICATION, 4, {FPKI_POLICY(45, 83)}},
    {TC_PIV_OID_POLICY_CARD_AUTHENTICATION, 4, {FPKI_POLICY(46, 84)}},
    {TC_PIV_OID_POLICY_CONTENT_SIGNING, 4, {PIVI_COMMON_SIGNING_POLICY}},
    {TC_PIV_OID_CONTENT_SIGNING, 2, {8, 7, 0, 0}},
};

/* CIV uses the PIV content-signing EKU from SP 800-73. */
static const oid_row civ_piv_ekus[] = {
    TC_OID_SIGNING_ROW,
};

/* CertiPath CIV certificate policies under 1.3.6.1.4.1.24019.1.1.2. */
static const oid_row civ_policy_oids[] = {
    {TC_PIV_OID_POLICY_SOFTWARE, 4, {1, 1, 2, 1}},
    {TC_PIV_OID_POLICY_AUTHENTICATION, 4, {1, 1, 2, 2}},
    {TC_PIV_OID_POLICY_CARD_AUTHENTICATION, 4, {1, 1, 2, 3}},
    {TC_PIV_OID_POLICY_CONTENT_SIGNING, 4, {1, 1, 2, 4}},
};

static const uint8_t fpki_common_content_signing[] = {
    0x60, 0x86, 0x48, 1, 0x65, 3, PIV_SIGNING_POLICY};
static const TC_bytes content_signing_policy = {fpki_common_content_signing,
                                                sizeof fpki_common_content_signing};

static const uint8_t fpki_pivi_fbca_content_signing[] = {
    0x60, 0x86, 0x48, 1, 0x65, 3, PIVI_BRIDGE_SIGNING_POLICY};
static const uint8_t fpki_pivi_common_content_signing[] = {
    0x60, 0x86, 0x48, 1, 0x65, 3, PIVI_COMMON_SIGNING_POLICY};
static const TC_bytes pivi_content_signing_policies[2] = {
    {fpki_pivi_fbca_content_signing, sizeof fpki_pivi_fbca_content_signing},
    {fpki_pivi_common_content_signing, sizeof fpki_pivi_common_content_signing},
};

static int profile_known(TC_PIV_oid_profile profile)
{
#if TC_PIV_HAS_TWIC_SIGNER_OIDS
  if (profile == TC_PIV_OIDS_TWIC_COMPATIBLE)
    return 1;
#endif
  return profile == TC_PIV_OIDS_ONLY || profile == TC_PIV_OIDS_PIVI || profile == TC_PIV_OIDS_CIV;
}

TC_PIV_oid tc_piv_oid_identify(TC_bytes oid, TC_PIV_oid_profile profile)
{
  if (!oid.data || !profile_known(profile))
    return TC_PIV_OID_UNKNOWN;
  if (oid.length > sizeof piv_root && !memcmp(oid.data, piv_root, sizeof piv_root)) {
    const uint8_t* const suffix = oid.data + sizeof piv_root;
    const size_t suffix_len = oid.length - sizeof piv_root;
    TC_PIV_oid found = tc_piv_match_rows(suffix, suffix_len, shared_piv_oids,
                                         sizeof shared_piv_oids / sizeof *shared_piv_oids);
    if (found != TC_PIV_OID_UNKNOWN)
      return found;
    if (profile == TC_PIV_OIDS_ONLY || profile == TC_PIV_OIDS_TWIC_COMPATIBLE)
      return tc_piv_match_rows(suffix, suffix_len, piv_only_oids,
                               sizeof piv_only_oids / sizeof *piv_only_oids);
    if (profile == TC_PIV_OIDS_PIVI)
      return tc_piv_match_rows(suffix, suffix_len, pivi_oids, sizeof pivi_oids / sizeof *pivi_oids);
    if (profile == TC_PIV_OIDS_CIV)
      return tc_piv_match_rows(suffix, suffix_len, civ_piv_ekus,
                               sizeof civ_piv_ekus / sizeof *civ_piv_ekus);
  }
  if (profile == TC_PIV_OIDS_CIV && oid.length > sizeof civ_root &&
      !memcmp(oid.data, civ_root, sizeof civ_root))
    return tc_piv_match_rows(oid.data + sizeof civ_root, oid.length - sizeof civ_root,
                             civ_policy_oids, sizeof civ_policy_oids / sizeof *civ_policy_oids);
#if TC_PIV_HAS_TWIC_SIGNER_OIDS
  /* TWIC Part 2 v5 section 6: TWIC readers accept either namespace. */
  if (profile == TC_PIV_OIDS_TWIC_COMPATIBLE)
    return tc_twic_oid_identify(oid);
#endif
  return TC_PIV_OID_UNKNOWN;
}

#if TC_ENABLE_PIV_OIDS
TC_PIV_oid TC_PIV_oid_identify(TC_bytes oid, TC_PIV_oid_profile profile)
{
  return tc_piv_oid_identify(oid, profile);
}

TC_bytes TC_PIV_civ_content_signing_policy(void)
{
  static const uint8_t oid[] = {0x2b, 6, 1, 4, 1, 0x81, 0xbb, 0x53, 1, 1, 2, 4};
  return (TC_bytes){oid, sizeof oid};
}
#endif

const TC_bytes* tc_piv_content_signing_policy_oid(void)
{
  return &content_signing_policy;
}

const TC_bytes* tc_pivi_content_signing_policy_oids(size_t* count)
{
  if (count)
    *count = sizeof pivi_content_signing_policies / sizeof *pivi_content_signing_policies;
  return pivi_content_signing_policies;
}
#endif
#endif
