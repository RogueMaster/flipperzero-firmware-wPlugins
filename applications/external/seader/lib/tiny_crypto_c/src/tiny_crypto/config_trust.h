/*
 * SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
/* Certification paths, trust anchors and revocation.
 * Configuration: docs/configuration.md. Contracts: docs/api.md. */
#ifndef TINY_CRYPTO_CONFIG_RESOLVING
#include "config.h"
#else

/* Certificate processing layers. TC_ENABLE_X509 covers borrowed certificate
 * views. Path, revocation, CMS, CMS validation, and credential composition are
 * opt-in. */
#ifndef TC_ENABLE_PIV_OIDS
#define TC_ENABLE_PIV_OIDS TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
/* CITE test builds replace the corresponding production identifiers. */
#ifndef TC_PIV_CITE_TEST_OIDS
#define TC_PIV_CITE_TEST_OIDS 0
#endif
#if TC_PIV_CITE_TEST_OIDS != 0 && TC_PIV_CITE_TEST_OIDS != 1
#error "TC_PIV_CITE_TEST_OIDS must be 0 or 1"
#endif
#ifndef TC_ENABLE_X509_PATH
#define TC_ENABLE_X509_PATH TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_TAF_ENABLE_CERTIFICATE
#define TC_TAF_ENABLE_CERTIFICATE TC_ENABLE_TRUST_ANCHOR_FORMAT
#endif
#ifndef TC_TAF_ENABLE_TBS_CERTIFICATE
#define TC_TAF_ENABLE_TBS_CERTIFICATE TC_ENABLE_TRUST_ANCHOR_FORMAT
#endif
#ifndef TC_TAF_ENABLE_TRUST_ANCHOR_INFO
#define TC_TAF_ENABLE_TRUST_ANCHOR_INFO TC_ENABLE_TRUST_ANCHOR_FORMAT
#endif
#if (TC_ENABLE_TRUST_ANCHOR_FORMAT != 0 && TC_ENABLE_TRUST_ANCHOR_FORMAT != 1) ||                  \
    (TC_TAF_ENABLE_CERTIFICATE != 0 && TC_TAF_ENABLE_CERTIFICATE != 1) ||                          \
    (TC_TAF_ENABLE_TBS_CERTIFICATE != 0 && TC_TAF_ENABLE_TBS_CERTIFICATE != 1) ||                  \
    (TC_TAF_ENABLE_TRUST_ANCHOR_INFO != 0 && TC_TAF_ENABLE_TRUST_ANCHOR_INFO != 1)
#error "Trust-anchor format switches must be 0 or 1"
#endif
#if TC_ENABLE_TRUST_ANCHOR_FORMAT && !TC_TAF_ENABLE_CERTIFICATE &&                                 \
    !TC_TAF_ENABLE_TBS_CERTIFICATE && !TC_TAF_ENABLE_TRUST_ANCHOR_INFO
#error "Trust-anchor format requires at least one choice"
#endif
#if !TC_ENABLE_TRUST_ANCHOR_FORMAT &&                                                              \
    (TC_TAF_ENABLE_CERTIFICATE || TC_TAF_ENABLE_TBS_CERTIFICATE ||                                 \
     TC_TAF_ENABLE_TRUST_ANCHOR_INFO)
#error "Trust-anchor choices require trust-anchor format"
#endif
#ifndef TC_ENABLE_X509_REVOCATION
#define TC_ENABLE_X509_REVOCATION TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_ENABLE_X509_CRL_RESOLVE
#define TC_ENABLE_X509_CRL_RESOLVE TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#if TC_ENABLE_X509_CRL_RESOLVE != 0 && TC_ENABLE_X509_CRL_RESOLVE != 1
#error "TC_ENABLE_X509_CRL_RESOLVE must be 0 or 1"
#endif
#define TC_X509_NEEDS_CRL_RESOLVE (TC_ENABLE_X509_CRL_RESOLVE || TC_ENABLE_X509_REVOCATION)
#ifndef TC_ENABLE_X509_REVOCATION_COVERAGE
#define TC_ENABLE_X509_REVOCATION_COVERAGE TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#if TC_ENABLE_X509_REVOCATION_COVERAGE != 0 && TC_ENABLE_X509_REVOCATION_COVERAGE != 1
#error "TC_ENABLE_X509_REVOCATION_COVERAGE must be 0 or 1"
#endif
#if TC_ENABLE_X509_REVOCATION_COVERAGE && !TC_X509_NEEDS_CRL_RESOLVE
#error "X.509 revocation coverage requires CRL resolution"
#endif
#ifndef TC_ENABLE_X509_CRL_PREPARE_MEMORY
#define TC_ENABLE_X509_CRL_PREPARE_MEMORY TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#if TC_ENABLE_X509_CRL_PREPARE_MEMORY != 0 && TC_ENABLE_X509_CRL_PREPARE_MEMORY != 1
#error "TC_ENABLE_X509_CRL_PREPARE_MEMORY must be 0 or 1"
#endif
#if TC_ENABLE_X509_CRL_PREPARE_MEMORY && (!TC_ENABLE_DER || !TC_ENABLE_TLV)
#error "Memory-backed CRL preparation requires DER and TLV"
#endif
#ifndef TC_ENABLE_X509_CRL_PREPARE_SOURCE
#define TC_ENABLE_X509_CRL_PREPARE_SOURCE TC_ENABLE_X509_REVOCATION
#endif
#if TC_ENABLE_X509_CRL_PREPARE_SOURCE != 0 && TC_ENABLE_X509_CRL_PREPARE_SOURCE != 1
#error "TC_ENABLE_X509_CRL_PREPARE_SOURCE must be 0 or 1"
#endif
#if TC_ENABLE_X509_CRL_PREPARE_SOURCE && (!TC_ENABLE_DER || !TC_ENABLE_TLV)
#error "Source CRL preparation requires DER and TLV"
#endif
#define TC_X509_NEEDS_CRL_PREPARE                                                                  \
  (TC_ENABLE_X509_CRL_PREPARE_MEMORY || TC_ENABLE_X509_CRL_PREPARE_SOURCE)
#define TC_X509_NEEDS_CRL_ENTRIES (TC_X509_NEEDS_CRL_PREPARE || TC_X509_NEEDS_CRL_RESOLVE)
#ifndef TC_ENABLE_X509_CRL_VERIFY_PREPARED
#define TC_ENABLE_X509_CRL_VERIFY_PREPARED TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#if TC_ENABLE_X509_CRL_VERIFY_PREPARED != 0 && TC_ENABLE_X509_CRL_VERIFY_PREPARED != 1
#error "TC_ENABLE_X509_CRL_VERIFY_PREPARED must be 0 or 1"
#endif
#if TC_ENABLE_X509_CRL_VERIFY_PREPARED && !TC_X509_NEEDS_CRL_PREPARE
#error "Prepared CRL signature verification requires CRL preparation"
#endif
#define TC_CRL_PREPARE_ALL_ENABLED 32u
#ifndef TC_X509_CRL_PREPARE_HASH_ALGORITHMS
#define TC_X509_CRL_PREPARE_HASH_ALGORITHMS TC_CRL_PREPARE_ALL_ENABLED
#endif
#ifndef TC_X509_CRL_PREPARE_SOURCE_HASH_ALGORITHMS
#define TC_X509_CRL_PREPARE_SOURCE_HASH_ALGORITHMS TC_CRL_PREPARE_ALL_ENABLED
#endif
#define TC_CRL_PREPARE_HASH_PROVIDERS                                                              \
  (TC_ENABLE_SHA1 | (TC_ENABLE_SHA224 << 1) | (TC_ENABLE_SHA256 << 2) | (TC_ENABLE_SHA384 << 3) |  \
   (TC_ENABLE_SHA512 << 4))
#if TC_X509_CRL_PREPARE_HASH_ALGORITHMS != 0 &&                                                    \
    TC_X509_CRL_PREPARE_HASH_ALGORITHMS != TC_CRL_PREPARE_ALL_ENABLED &&                           \
    (!TC_ENABLE_X509_CRL_PREPARE_MEMORY ||                                                         \
     (TC_X509_CRL_PREPARE_HASH_ALGORITHMS & TC_CRL_PREPARE_HASH_PROVIDERS) !=                      \
         TC_X509_CRL_PREPARE_HASH_ALGORITHMS)
#error "Memory CRL preparation requires its selected hash providers"
#endif
#if TC_X509_CRL_PREPARE_SOURCE_HASH_ALGORITHMS != 0 &&                                             \
    TC_X509_CRL_PREPARE_SOURCE_HASH_ALGORITHMS != TC_CRL_PREPARE_ALL_ENABLED &&                    \
    (!TC_ENABLE_X509_CRL_PREPARE_SOURCE ||                                                         \
     (TC_X509_CRL_PREPARE_SOURCE_HASH_ALGORITHMS & TC_CRL_PREPARE_HASH_PROVIDERS) !=               \
         TC_X509_CRL_PREPARE_SOURCE_HASH_ALGORITHMS)
#error "Source CRL preparation requires its selected hash providers"
#endif
#undef TC_CRL_PREPARE_HASH_PROVIDERS
#ifndef TC_ENABLE_X509_CRL_READ
#define TC_ENABLE_X509_CRL_READ TC_ENABLE_X509_REVOCATION
#endif
#if TC_ENABLE_X509_CRL_READ != 0 && TC_ENABLE_X509_CRL_READ != 1
#error "TC_ENABLE_X509_CRL_READ must be 0 or 1"
#endif
#if TC_ENABLE_X509_CRL_READ && (!TC_ENABLE_DER || !TC_ENABLE_TLV)
#error "CRL parsing requires DER and TLV"
#endif
#ifndef TC_ENABLE_X509_CRL_INDEX
#define TC_ENABLE_X509_CRL_INDEX TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#if TC_ENABLE_X509_CRL_INDEX != 0 && TC_ENABLE_X509_CRL_INDEX != 1
#error "TC_ENABLE_X509_CRL_INDEX must be 0 or 1"
#endif
#if TC_ENABLE_X509_CRL_INDEX && (!TC_ENABLE_DER || !TC_ENABLE_TLV)
#error "X.509 CRL indexing requires DER and TLV"
#endif
#define TC_X509_NEEDS_CRL_INDEX (TC_ENABLE_X509_CRL_INDEX || TC_ENABLE_X509_REVOCATION)
#if TC_ENABLE_X509_CRL_RESOLVE && (!TC_X509_NEEDS_CRL_INDEX || !TC_X509_NEEDS_PATH_SEARCH)
#error "Standalone CRL resolution requires CRL indexing and X.509 path discovery"
#endif
#define TC_X509_NEEDS_CRL_READ                                                                     \
  (TC_ENABLE_X509_CRL_READ || TC_X509_NEEDS_CRL_PREPARE || TC_X509_NEEDS_CRL_INDEX)
#ifndef TC_ENABLE_X509_CRL_EXTENSIONS
#define TC_ENABLE_X509_CRL_EXTENSIONS TC_ENABLE_X509_REVOCATION
#endif
#if TC_ENABLE_X509_CRL_EXTENSIONS != 0 && TC_ENABLE_X509_CRL_EXTENSIONS != 1
#error "TC_ENABLE_X509_CRL_EXTENSIONS must be 0 or 1"
#endif
#if TC_ENABLE_X509_CRL_EXTENSIONS && (!TC_ENABLE_DER || !TC_ENABLE_TLV)
#error "CRL extension parsing requires DER and TLV"
#endif
#define TC_X509_NEEDS_CRL_EXTENSIONS                                                               \
  (TC_ENABLE_X509_CRL_EXTENSIONS || TC_X509_NEEDS_CRL_PREPARE || TC_X509_NEEDS_CRL_INDEX)
#ifndef TC_ENABLE_X509_OCSP
#define TC_ENABLE_X509_OCSP TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_ENABLE_X509_OCSP_READ
#define TC_ENABLE_X509_OCSP_READ TC_ENABLE_X509_OCSP
#endif
#ifndef TC_ENABLE_X509_OCSP_REQUEST
#define TC_ENABLE_X509_OCSP_REQUEST TC_ENABLE_X509_OCSP
#endif
#if TC_ENABLE_X509_OCSP_READ != 0 && TC_ENABLE_X509_OCSP_READ != 1
#error "TC_ENABLE_X509_OCSP_READ must be 0 or 1"
#endif
#if TC_ENABLE_X509_OCSP_REQUEST != 0 && TC_ENABLE_X509_OCSP_REQUEST != 1
#error "TC_ENABLE_X509_OCSP_REQUEST must be 0 or 1"
#endif
#if (TC_ENABLE_X509_OCSP_VERIFY != 0 && TC_ENABLE_X509_OCSP_VERIFY != 1) ||                        \
    (TC_ENABLE_X509_OCSP_REQUEST_FROM_CERTIFICATE != 0 &&                                          \
     TC_ENABLE_X509_OCSP_REQUEST_FROM_CERTIFICATE != 1)
#error "OCSP verify and certificate request switches must be 0 or 1"
#endif
#define TC_X509_NEEDS_OCSP_VERIFY (TC_ENABLE_X509_OCSP || TC_ENABLE_X509_OCSP_VERIFY)
#define TC_X509_NEEDS_OCSP_REQUEST_ENCODE                                                          \
  (TC_ENABLE_X509_OCSP || TC_ENABLE_X509_OCSP_REQUEST_FROM_CERTIFICATE)
#define TC_OCSP_REQUEST_HASH_SHA1 1u
#define TC_OCSP_REQUEST_HASH_SHA256 4u
#define TC_OCSP_REQUEST_HASH_ALL_ENABLED 32u
#ifndef TC_X509_OCSP_REQUEST_HASH_ALGORITHMS
#define TC_X509_OCSP_REQUEST_HASH_ALGORITHMS TC_OCSP_REQUEST_HASH_ALL_ENABLED
#endif
#if TC_X509_OCSP_REQUEST_HASH_ALGORITHMS != 0 &&                                                   \
    TC_X509_OCSP_REQUEST_HASH_ALGORITHMS != TC_OCSP_REQUEST_HASH_ALL_ENABLED
#define TC_OCSP_REQUEST_HASH_PROVIDERS                                                             \
  ((TC_ENABLE_SHA1 ? TC_OCSP_REQUEST_HASH_SHA1 : 0u) |                                             \
   (TC_ENABLE_SHA256 ? TC_OCSP_REQUEST_HASH_SHA256 : 0u))
#if !TC_X509_NEEDS_OCSP_REQUEST_ENCODE ||                                                          \
    (TC_X509_OCSP_REQUEST_HASH_ALGORITHMS & ~TC_OCSP_REQUEST_HASH_PROVIDERS)
#error                                                                                             \
    "OCSP request hash selection requires the certificate request encoder and its selected hash providers"
#endif
#undef TC_OCSP_REQUEST_HASH_PROVIDERS
#endif
#if TC_ENABLE_X509_OCSP_READ && (!TC_ENABLE_DER || !TC_ENABLE_TLV)
#error "OCSP response parsing requires DER and TLV"
#endif
#if (TC_ENABLE_X509_OCSP_VERIFY || TC_ENABLE_X509_OCSP_REQUEST_FROM_CERTIFICATE) &&                \
    (!TC_ENABLE_DER || !TC_ENABLE_TLV)
#error "OCSP verification and certificate request encoding require DER and TLV"
#endif
#define TC_X509_NEEDS_OCSP_PARSE (TC_X509_NEEDS_OCSP_VERIFY || TC_ENABLE_X509_OCSP_READ)

#endif
