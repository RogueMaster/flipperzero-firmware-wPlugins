/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* PIV and TWIC signed-object envelopes: CMS profiles for CHUID, biometric and security objects.
 * Standards: SP 800-73-5 Part 1, SP 800-76-2 section 9.3, FIPS 201-3,
 * TWIC Part 2 v5.
 * Configuration: TC_PIV_ENABLE_CMS_CHUID, TC_PIV_ENABLE_CMS_BIOMETRIC,
 * TC_PIV_ENABLE_CMS_SECURITY or TC_ENABLE_PIV_OBJECTS.
 * Contracts: docs/api.md. Guide: docs/cms.md. */
#ifndef TINY_CRYPTO_PIV_CMS_H_
#define TINY_CRYPTO_PIV_CMS_H_
#include <tiny_crypto/cms.h>
#include <tiny_crypto/piv_cbeff.h>
#include <tiny_crypto/piv_oid.h>
#ifdef __cplusplus
extern "C" {
#endif

/** Identifies which card object supplies the signed CMS content. */
typedef enum {
  TC_PIV_CMS_CHUID,
  TC_PIV_CMS_BIOMETRIC,
  /* FIPS 201-1 section 4.4.2: FASC-N required, entryUUID optional. */
  TC_PIV_CMS_BIOMETRIC_FIPS201_1,
  TC_PIV_CMS_SECURITY
} TC_PIV_CMS_kind;
/** Parsed CMS fields and object-specific values used to verify a card object's signature. */
typedef struct {
  TC_CMS_signed_data envelope;
  TC_CMS_signer_info signer;
  TC_CMS_signed_attributes attributes;
  TC_bytes certificate;
} TC_PIV_CMS_object;

#if TC_PIV_NEEDS_CMS
/** Read a single-signer PIV or TWIC CMS profile.
 * - CHUID: SP 800-73-5 Part 1 section 3.1.2.1. Detached content, one
 *   embedded certificate and a version 1 signer.
 * - BIOMETRIC: SP 800-76-2 section 9.3. Detached content, an optional
 *   certificate, and required FASC-N and entryUUID attributes.
 * - BIOMETRIC_FIPS201_1: FIPS 201-1 section 4.4.2. As BIOMETRIC with an optional
 *   entryUUID.
 * - SECURITY: SP 800-73-5 Part 1 section 3.1.7. Attached LDS content
 *   (1.3.27.1.1.1), no certificate, and an issuer/serial or subject key
 *   identifier signer. Signer name and card identifiers are optional.
 * Every profile needs SignedData version 3, no revocations, matching content
 * type attributes, the signer's digest listed in digestAlgorithms and, except
 * SECURITY, a pivSigner-DN attribute. policy selects the envelope and
 * attribute encodings and the attribute handling. attribute_oids must be
 * TC_CMS_ATTRIBUTE_OIDS_PIV or TC_CMS_ATTRIBUTE_OIDS_PIV_TWIC. PIV_TWIC also
 * accepts the TWIC FASC-N attribute from TWIC Part 2 v5 and v11 section 6 when
 * TC_ENABLE_TWIC or TC_PIV_CMS_TWIC_OIDS is set. Both policies use the PIV
 * content-type identifiers for CHUID and biometric objects.
 * - out holds borrowed views, including the optional encoded certificate.
 *   Validate that certificate with TC_X509_read. A biometric signature
 *   without a certificate requires the CHUID signing key.
 * - policy is copied at entry. encoded, limits, frames, work and out must be
 *   disjoint. Select BER support to read BER envelopes or attributes.
 *
 * Work covers storage checks, the envelope, the certificate set, the single
 * SignerInfo, its signed attributes and the listed digest algorithms.
 * Returns OK with out written. ARGUMENT for an unknown kind, NULL or unknown
 * policy values, another attribute_oids value, NULL storage or overlap, with
 * all state unchanged. LIMIT for exhausted limits, frames or work.
 * UNSUPPORTED for a disabled object profile, an unknown hash or a rejected attribute. INVALID
 * for any profile or schema failure. out changes only on OK. Frames and work
 * are provisional on failure. The application authenticates the content,
 * binds identifiers and validates signer usage, policy and trust, or uses
 * the validators in credential.h. */
TC_TLV_result TC_PIV_CMS_read(TC_bytes encoded, TC_PIV_CMS_kind kind,
                              const TC_CMS_verification_policy* policy, const TC_TLV_limits* limits,
                              TC_TLV_frames frames, size_t* work, TC_PIV_CMS_object* out);
#endif

#if TC_ENABLE_PIV_OBJECTS || TC_PIV_ENABLE_CMS_CHUID || TC_PIV_ENABLE_CMS_BIOMETRIC
/** Match the signed attributes of an object from TC_PIV_CMS_read against a
 * credential's 25-byte FASC-N and 16-byte CHUID GUID. Select the kind used
 * for reading. BIOMETRIC requires both attributes. BIOMETRIC_FIPS201_1 requires
 * FASC-N and checks entryUUID when present. CHUID and SECURITY check each
 * attribute present and permit either to be absent. Comparisons scan the
 * borrowed OCTET STRING chunks. For CHUID, also bind the identifiers in its
 * signed content to the card authentication certificate.
 * - object and its buffers stay stable. Inputs may overlap each other.
 *   frames, work and matched are disjoint from each other and every input.
 *
 * Work: one unit per storage comparison, then the scanned attribute bytes.
 * Returns OK and writes matched as 1 when every checked attribute matches and
 * 0 otherwise. ARGUMENT for NULL arguments, an unknown kind, identifiers of
 * the wrong length or overlap, with work and matched unchanged. INVALID for a
 * required attribute that is absent, before any work, or for a malformed
 * attribute. LIMIT for exhausted limits, frames or work. Errors leave matched
 * unchanged. Authenticate the object's signature and signer trust before
 * accepting a match. */
TC_TLV_result TC_PIV_CMS_identifiers_match(const TC_PIV_CMS_object* object, TC_PIV_CMS_kind kind,
                                           TC_bytes fascn, TC_bytes uuid,
                                           const TC_TLV_limits* limits, TC_TLV_frames frames,
                                           size_t* work, int* matched);
#endif

#ifdef __cplusplus
}
#endif
#endif
