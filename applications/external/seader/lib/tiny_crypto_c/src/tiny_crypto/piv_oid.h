/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* Registered PIV, TWIC, PIV-I, and CIV object identifiers and their paired
 * classification.
 * Standards: FIPS 201-3, TWIC Part 2 v5/v11 section 6, FPKI Common Policy
 * v2.13 section 1.2, FPKI PIV-I Certificate and CRL Profiles v1.3, CertiPath
 * Object Identifiers Arc v4.0.
 * Configuration: TC_ENABLE_PIV_OIDS, TC_PIV_CITE_TEST_OIDS.
 * Limitations: unlisted aliases classify as unknown.
 * Contracts: docs/api.md. */
#ifndef TINY_CRYPTO_PIV_OID_H_
#define TINY_CRYPTO_PIV_OID_H_
#include <tiny_crypto/common.h>
#ifdef __cplusplus
extern "C" {
#endif

/** TC_PIV_CITE_TEST_OIDS selects the CITE Appendix A equivalents of the
 * Federal PIV and PIV-I certificate policies below. EKUs, CMS content,
 * names and the TWIC and CIV namespaces retain their assigned OIDs.
 *
 * OID acceptance profile:
 * - TC_PIV_OIDS_ONLY accepts Federal PIV identifiers under 2.16.840.1.101.3.
 * - TC_PIV_OIDS_TWIC_COMPATIBLE (requires TC_ENABLE_TWIC or the TWIC certificate
 *   identity selector) also accepts the
 *   TWIC root 1.3.6.1.4.1.29138 pairs from TWIC Part 2 section 6.
 * - TC_PIV_OIDS_PIVI accepts shared PIV CMS/SAN/cardAuth identifiers plus
 *   FPKI PIV-I certificate policies (FBCA .18/.19/.20 and Common Policy
 *   .45/.46/.47) and id-fpki-pivi-content-signing (2.16.840.1.101.3.8.7).
 * - TC_PIV_OIDS_CIV accepts shared SP 800-73 CMS/SAN/card-authentication
 *   identifiers, id-PIV-content-signing (2.16.840.1.101.3.6.7), and CertiPath
 *   CIV certificate policies under 1.3.6.1.4.1.24019.1.1.2. */
typedef enum {
  TC_PIV_OIDS_ONLY = 0,
  TC_PIV_OIDS_TWIC_COMPATIBLE = 1,
  TC_PIV_OIDS_PIVI = 2,
  TC_PIV_OIDS_CIV = 3
} TC_PIV_oid_profile;

/** Registered identifiers grouped by role. Comments list the recognized OIDs. */
typedef enum {
  TC_PIV_OID_UNKNOWN,
  /* Certificate policies. */
  TC_PIV_OID_POLICY_DIGITAL_SIGNATURE,   /* id-TWIC-digital-signature (TWIC only) */
  TC_PIV_OID_POLICY_COMMON,              /* id-fpki-common-policy, id-TWIC-key-management */
  TC_PIV_OID_POLICY_DEVICES,             /* id-fpki-common-devices, id-TWIC-devices */
  TC_PIV_OID_POLICY_AUTHENTICATION,      /* id-fpki-common-authentication, id-TWIC-authentication,
                                            id-fpki-certpcy-pivi-hardware,
                                            id-fpki-common-pivi-authentication, id-civHardware */
  TC_PIV_OID_POLICY_CARD_AUTHENTICATION, /* id-fpki-common-cardAuth, id-TWIC-cardAuth,
                                            id-fpki-certpcy-pivi-cardAuth,
                                            id-fpki-common-pivi-cardAuth,
                                            id-civCardAuthentication */
  /* CMS content types and signed attributes (FIPS 201-3 Tables B-1, B-2). */
  TC_PIV_OID_CHUID_CONTENT,     /* id-PIV-CHUIDSecurityObject */
  TC_PIV_OID_BIOMETRIC_CONTENT, /* id-PIV-biometricObject */
  TC_PIV_OID_SIGNER_NAME,       /* pivSigner-DN */
  TC_PIV_OID_FASCN,             /* pivFASC-N, twicFASC-N */
  /* Extended key usages. */
  TC_PIV_OID_CONTENT_SIGNING,     /* id-PIV-content-signing, id-TWIC-content-signing,
                                     id-fpki-pivi-content-signing */
  TC_PIV_OID_CARD_AUTHENTICATION, /* id-PIV-cardAuth, id-TWIC-cardAuth */
  /* Certificate extension. */
  TC_PIV_OID_BACKGROUND_CHECK, /* id-PIV-NACI, id-TWIC-interim */
  /* Content-signing certificate policies: id-fpki-common-piv-contentSigning,
   * id-fpki-certpcy-pivi-contentSigning, id-fpki-common-pivi-contentSigning,
   * id-civContentSigning. */
  TC_PIV_OID_POLICY_CONTENT_SIGNING,
  /* Software certificate policy: id-civSoftware (CIV only). */
  TC_PIV_OID_POLICY_SOFTWARE
} TC_PIV_oid;

#if TC_ENABLE_PIV_OIDS
/** Classify exact OID contents, excluding the ASN.1 tag and length.
 * Each profile accepts only the identifiers registered for its card class.
 * oid is borrowed for the call. Charges no work. Returns the matching value,
 * or UNKNOWN for unlisted or malformed contents, NULL data, an OID outside the
 * selected profile, or an unknown profile. Keep original OIDs for signatures
 * and X.509 policy processing. Recognition conveys no trust. */
TC_PIV_oid TC_PIV_oid_identify(TC_bytes oid, TC_PIV_oid_profile profile);

/** Return the exact contents of CertiPath id-civContentSigning
 * (1.3.6.1.4.1.24019.1.1.2.4), excluding its ASN.1 tag and length. The
 * returned span has static lifetime and must not be modified or freed. */
TC_bytes TC_PIV_civ_content_signing_policy(void);
#endif

#ifdef __cplusplus
}
#endif
#endif
