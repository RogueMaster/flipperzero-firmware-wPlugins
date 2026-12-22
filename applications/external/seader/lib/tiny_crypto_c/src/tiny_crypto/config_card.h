/*
 * SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
/* PIV secure messaging, card inventory and key proofs.
 * Configuration: docs/configuration.md. Contracts: docs/api.md. */
#ifndef TINY_CRYPTO_CONFIG_RESOLVING
#include "config.h"
#else

#ifndef TC_ENABLE_PIV_SM
#define TC_ENABLE_PIV_SM TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_PIV_SM_ENABLE_CS2
#define TC_PIV_SM_ENABLE_CS2 TC_PROFILE_VALUE(1, 1, 1, 1)
#endif
#ifndef TC_PIV_SM_ENABLE_CS7
#define TC_PIV_SM_ENABLE_CS7 TC_PROFILE_VALUE(1, 1, 1, 1)
#endif
#ifndef TC_PIV_SM_ENABLE_RAW_CS2
#define TC_PIV_SM_ENABLE_RAW_CS2 TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#ifndef TC_PIV_SM_ENABLE_RAW_CS7
#define TC_PIV_SM_ENABLE_RAW_CS7 TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#if (TC_ENABLE_PIV_SM != 0 && TC_ENABLE_PIV_SM != 1) ||                                            \
    (TC_PIV_SM_ENABLE_CS2 != 0 && TC_PIV_SM_ENABLE_CS2 != 1) ||                                    \
    (TC_PIV_SM_ENABLE_CS7 != 0 && TC_PIV_SM_ENABLE_CS7 != 1) ||                                    \
    (TC_PIV_SM_ENABLE_RAW_CS2 != 0 && TC_PIV_SM_ENABLE_RAW_CS2 != 1) ||                            \
    (TC_PIV_SM_ENABLE_RAW_CS7 != 0 && TC_PIV_SM_ENABLE_RAW_CS7 != 1)
#error "PIV SM switches must be 0 or 1"
#endif
#define TC_PIV_SM_CORE (TC_ENABLE_PIV_SM || TC_PIV_SM_ENABLE_RAW_CS2 || TC_PIV_SM_ENABLE_RAW_CS7)
#define TC_PIV_SM_HAS_CS2 (TC_PIV_SM_ENABLE_RAW_CS2 || (TC_ENABLE_PIV_SM && TC_PIV_SM_ENABLE_CS2))
#define TC_PIV_SM_HAS_CS7 (TC_PIV_SM_ENABLE_RAW_CS7 || (TC_ENABLE_PIV_SM && TC_PIV_SM_ENABLE_CS7))
/* A raw session opts in through the matching standalone CVC curve. The CVC
 * reader and X.509 can also be present for unrelated card operations. */
#define TC_PIV_SM_NEEDS_AUTHENTICATE                                                               \
  ((TC_ENABLE_PIV_SM && TC_PIV_CVC_VERIFY_BUNDLE) ||                                               \
   (TC_PIV_SM_HAS_CS2 && TC_ENABLE_PIV_CVC_VERIFY_P256) ||                                         \
   (TC_PIV_SM_HAS_CS7 && TC_ENABLE_PIV_CVC_VERIFY_P384))
#if TC_PIV_SM_CORE
#if !TC_ENABLE_AES || !TC_AES_ENABLE_DYNAMIC || !TC_ENABLE_SHA256 || !TC_ENABLE_SSKDF ||           \
    !TC_ENABLE_EC
#error "PIV SM requires dynamic AES, SHA-256, single-step KDF, and EC"
#endif
#if !TC_EC_ENABLE_USE
#error "PIV SM requires EC key use"
#endif
#if !TC_PIV_SM_HAS_CS2 && !TC_PIV_SM_HAS_CS7
#error "PIV SM requires at least one cipher suite"
#endif
#if TC_PIV_SM_HAS_CS2 && !TC_EC_ENABLE_P256
#error "CS2 requires P-256"
#endif
#if TC_PIV_SM_HAS_CS7 && (!TC_EC_ENABLE_P384 || !TC_ENABLE_SHA384)
#error "CS7 requires P-384 and SHA-384"
#endif
#if (TC_PIV_SM_HAS_CS2 && !(TC_AES_DYNAMIC_WIDTHS & 1)) ||                                         \
    (TC_PIV_SM_HAS_CS7 && !(TC_AES_DYNAMIC_WIDTHS & 4))
#error "PIV SM requires dynamic AES-128 for CS2 and dynamic AES-256 for CS7"
#endif
#if (TC_PIV_SM_HAS_CS2 && !(TC_EC_PUBLIC_MASK & TC_EC_ECDH_MASK & TC_EC_CURVE_P256_BIT)) ||        \
    (TC_PIV_SM_HAS_CS7 && !(TC_EC_PUBLIC_MASK & TC_EC_ECDH_MASK & TC_EC_CURVE_P384_BIT))
#error "PIV SM requires EC public-key derivation and ECDH for each selected cipher suite"
#endif
#endif

/* PIV secure messaging framing on a PIV card link: key establishment,
 * protected commands and responses. */
#ifndef TC_ENABLE_PIV_SM_APDU
#define TC_ENABLE_PIV_SM_APDU TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#if TC_ENABLE_PIV_SM_APDU != 0 && TC_ENABLE_PIV_SM_APDU != 1
#error "TC_ENABLE_PIV_SM_APDU must be 0 or 1"
#endif
#if TC_ENABLE_PIV_SM_APDU && (!TC_ENABLE_PIV_COMMAND || !TC_PIV_SM_CORE)
#error "PIV secure messaging framing requires PIV card commands and a PIV SM cipher suite"
#endif

/* PIV virtual contact interface: the Discovery Object read over the link and
 * the pairing-code VERIFY under secure messaging. */
#ifndef TC_ENABLE_PIV_VCI
#define TC_ENABLE_PIV_VCI TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#if TC_ENABLE_PIV_VCI != 0 && TC_ENABLE_PIV_VCI != 1
#error "TC_ENABLE_PIV_VCI must be 0 or 1"
#endif
#if TC_ENABLE_PIV_VCI && (!TC_ENABLE_PIV_SM_APDU || !TC_ENABLE_TLV)
#error "The PIV virtual contact interface requires PIV secure messaging framing and TLV"
#endif

/* PIV and TWIC data object catalogs and the access-rule-aware inventory. */
#ifndef TC_ENABLE_PIV_CATALOG
#define TC_ENABLE_PIV_CATALOG TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_ENABLE_PIV_INVENTORY
#define TC_ENABLE_PIV_INVENTORY TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#ifndef TC_PIV_INVENTORY_ENABLE_PIV
#define TC_PIV_INVENTORY_ENABLE_PIV TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#ifndef TC_PIV_INVENTORY_ENABLE_TWIC_LEGACY
#define TC_PIV_INVENTORY_ENABLE_TWIC_LEGACY TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#ifndef TC_PIV_INVENTORY_ENABLE_TWIC_NEXGEN
#define TC_PIV_INVENTORY_ENABLE_TWIC_NEXGEN TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#ifndef TC_PIV_ENABLE_CATALOG_ACCESS
#define TC_PIV_ENABLE_CATALOG_ACCESS TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#if TC_PIV_ENABLE_CATALOG_ACCESS != 0 && TC_PIV_ENABLE_CATALOG_ACCESS != 1
#error "TC_PIV_ENABLE_CATALOG_ACCESS must be 0 or 1"
#endif
#ifndef TC_PIV_ENABLE_CATALOG_TABLE
#define TC_PIV_ENABLE_CATALOG_TABLE TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#ifndef TC_PIV_ENABLE_TWIC_LEGACY_CATALOG
#define TC_PIV_ENABLE_TWIC_LEGACY_CATALOG TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#ifndef TC_PIV_ENABLE_TWIC_NEXGEN_CATALOG
#define TC_PIV_ENABLE_TWIC_NEXGEN_CATALOG TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#if (TC_PIV_ENABLE_CATALOG_TABLE != 0 && TC_PIV_ENABLE_CATALOG_TABLE != 1) ||                      \
    (TC_PIV_ENABLE_TWIC_LEGACY_CATALOG != 0 && TC_PIV_ENABLE_TWIC_LEGACY_CATALOG != 1) ||          \
    (TC_PIV_ENABLE_TWIC_NEXGEN_CATALOG != 0 && TC_PIV_ENABLE_TWIC_NEXGEN_CATALOG != 1)
#error "Catalog table switches must be 0 or 1"
#endif
#define TC_PIV_HAS_CATALOG_TABLE (TC_PIV_ENABLE_CATALOG_TABLE || TC_ENABLE_PIV_CATALOG)
#define TC_PIV_HAS_TWIC_LEGACY_CATALOG                                                             \
  (TC_PIV_ENABLE_TWIC_LEGACY_CATALOG || (TC_ENABLE_PIV_CATALOG && TC_ENABLE_TWIC))
#define TC_PIV_HAS_TWIC_NEXGEN_CATALOG                                                             \
  (TC_PIV_ENABLE_TWIC_NEXGEN_CATALOG || (TC_ENABLE_PIV_CATALOG && TC_ENABLE_TWIC))
#define TC_PIV_HAS_TWIC_CATALOG (TC_PIV_HAS_TWIC_LEGACY_CATALOG || TC_PIV_HAS_TWIC_NEXGEN_CATALOG)
#define TC_PIV_HAS_CATALOG (TC_PIV_HAS_CATALOG_TABLE || TC_PIV_HAS_TWIC_CATALOG)
#if TC_PIV_ENABLE_CATALOG_ACCESS && !TC_PIV_HAS_CATALOG
#error "PIV catalog access requires a card application catalog"
#endif
#if TC_ENABLE_PIV_CATALOG != 0 && TC_ENABLE_PIV_CATALOG != 1
#error "TC_ENABLE_PIV_CATALOG must be 0 or 1"
#endif
#if TC_ENABLE_PIV_CATALOG && !TC_ENABLE_PIV_COMMAND
#error "The PIV catalog requires PIV card commands"
#endif
#if TC_ENABLE_PIV_INVENTORY != 0 && TC_ENABLE_PIV_INVENTORY != 1
#error "TC_ENABLE_PIV_INVENTORY must be 0 or 1"
#endif
#if (TC_PIV_INVENTORY_ENABLE_PIV != 0 && TC_PIV_INVENTORY_ENABLE_PIV != 1) ||                      \
    (TC_PIV_INVENTORY_ENABLE_TWIC_LEGACY != 0 && TC_PIV_INVENTORY_ENABLE_TWIC_LEGACY != 1) ||      \
    (TC_PIV_INVENTORY_ENABLE_TWIC_NEXGEN != 0 && TC_PIV_INVENTORY_ENABLE_TWIC_NEXGEN != 1)
#error "Inventory profile switches must be 0 or 1"
#endif
#if TC_ENABLE_PIV_INVENTORY &&                                                                     \
    (!TC_ENABLE_PIV_COMMAND ||                                                                     \
     !(TC_PIV_INVENTORY_ENABLE_PIV || TC_PIV_INVENTORY_ENABLE_TWIC_LEGACY ||                       \
       TC_PIV_INVENTORY_ENABLE_TWIC_NEXGEN) ||                                                     \
     (TC_PIV_INVENTORY_ENABLE_PIV && !TC_PIV_HAS_CATALOG_TABLE) ||                                 \
     (TC_PIV_INVENTORY_ENABLE_TWIC_LEGACY &&                                                       \
      (!TC_PIV_HAS_TWIC_LEGACY_CATALOG || !TC_ENABLE_TWIC)) ||                                     \
     (TC_PIV_INVENTORY_ENABLE_TWIC_NEXGEN &&                                                       \
      (!TC_PIV_HAS_TWIC_NEXGEN_CATALOG || !TC_ENABLE_TWIC)))
#error "Inventory requires card commands and the selected profiles' catalog and application support"
#endif
#define TC_PIV_NEEDS_INVENTORY (TC_ENABLE_PIV_CATALOG || TC_ENABLE_PIV_INVENTORY)

/* Key proofs: a card key signs a fresh challenge over GENERAL AUTHENTICATE
 * under the SP 800-78-5 key policy. */
#ifndef TC_ENABLE_PIV_KEY_PROOF
#define TC_ENABLE_PIV_KEY_PROOF TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#if TC_ENABLE_PIV_KEY_PROOF != 0 && TC_ENABLE_PIV_KEY_PROOF != 1
#error "TC_ENABLE_PIV_KEY_PROOF must be 0 or 1"
#endif
#ifndef TC_ENABLE_TWIC_NEXGEN_KEY_PROOF
#define TC_ENABLE_TWIC_NEXGEN_KEY_PROOF TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#if TC_ENABLE_TWIC_NEXGEN_KEY_PROOF != 0 && TC_ENABLE_TWIC_NEXGEN_KEY_PROOF != 1
#error "TC_ENABLE_TWIC_NEXGEN_KEY_PROOF must be 0 or 1"
#endif
#define TC_PIV_NEEDS_KEY_PROOF (TC_ENABLE_PIV_KEY_PROOF || TC_ENABLE_TWIC_NEXGEN_KEY_PROOF)
/* Zero selects no RSA padding and makes RSA NEXGEN proofs unsupported. */
#define TC_TWIC_NEXGEN_KEY_PROOF_V15 (1u << 0)
#define TC_TWIC_NEXGEN_KEY_PROOF_PSS (1u << 1)
#define TC_TWIC_NEXGEN_KEY_PROOF_ALL_PADDING 3u
#ifndef TC_TWIC_NEXGEN_KEY_PROOF_PADDING
#define TC_TWIC_NEXGEN_KEY_PROOF_PADDING TC_TWIC_NEXGEN_KEY_PROOF_ALL_PADDING
#endif
#if TC_TWIC_NEXGEN_KEY_PROOF_PADDING < 0 ||                                                        \
    TC_TWIC_NEXGEN_KEY_PROOF_PADDING > TC_TWIC_NEXGEN_KEY_PROOF_ALL_PADDING
#error "Invalid TWIC NEXGEN key proof padding selection"
#endif
#ifndef TC_TWIC_NEXGEN_KEY_PROOF_ECDSA_P384
#define TC_TWIC_NEXGEN_KEY_PROOF_ECDSA_P384 TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#if TC_TWIC_NEXGEN_KEY_PROOF_ECDSA_P384 != 0 && TC_TWIC_NEXGEN_KEY_PROOF_ECDSA_P384 != 1
#error "TC_TWIC_NEXGEN_KEY_PROOF_ECDSA_P384 must be 0 or 1"
#endif
#define TC_PIV_KEY_PROOF_ECDSA_P256 (1u << 0)
#define TC_PIV_KEY_PROOF_ECDSA_P384 (1u << 1)
#define TC_PIV_KEY_PROOF_RSA_V15_1024 (1u << 2)
#define TC_PIV_KEY_PROOF_RSA_V15_2048 (1u << 3)
#define TC_PIV_KEY_PROOF_RSA_V15_3072 (1u << 4)
#define TC_PIV_KEY_PROOF_RSA_PSS_1024 (1u << 5)
#define TC_PIV_KEY_PROOF_RSA_PSS_2048 (1u << 6)
#define TC_PIV_KEY_PROOF_RSA_PSS_3072 (1u << 7)
#define TC_PIV_KEY_PROOF_ALL_ALGORITHMS 255u
#ifndef TC_PIV_KEY_PROOF_ALGORITHMS
#define TC_PIV_KEY_PROOF_ALGORITHMS TC_PIV_KEY_PROOF_ALL_ALGORITHMS
#endif
#if TC_PIV_KEY_PROOF_ALGORITHMS < 0 || TC_PIV_KEY_PROOF_ALGORITHMS > TC_PIV_KEY_PROOF_ALL_ALGORITHMS
#error "Invalid PIV key proof algorithm selection"
#endif
#if TC_PIV_NEEDS_KEY_PROOF &&                                                                      \
    (!TC_ENABLE_PIV_COMMAND || !TC_ENABLE_KEY_CHALLENGE || !TC_X509_NEEDS_CERTIFICATE)
#error "PIV key proofs require PIV card commands, key challenges and the X.509 reader"
#endif

/* Composed card check: a report of every check on a card inventory, key
 * proofs and requirement-based acceptance. */
#ifndef TC_ENABLE_PIV_CARD_CHECK
#define TC_ENABLE_PIV_CARD_CHECK TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#if TC_ENABLE_PIV_CARD_CHECK != 0 && TC_ENABLE_PIV_CARD_CHECK != 1
#error "TC_ENABLE_PIV_CARD_CHECK must be 0 or 1"
#endif
#ifndef TC_ENABLE_PIV_CARD_CERTIFICATE_VALIDATION
#define TC_ENABLE_PIV_CARD_CERTIFICATE_VALIDATION TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#if TC_ENABLE_PIV_CARD_CERTIFICATE_VALIDATION != 0 && TC_ENABLE_PIV_CARD_CERTIFICATE_VALIDATION != 1
#error "TC_ENABLE_PIV_CARD_CERTIFICATE_VALIDATION must be 0 or 1"
#endif
#define TC_PIV_NEEDS_CARD_CERTIFICATE_VALIDATION                                                   \
  (TC_ENABLE_PIV_CARD_CHECK || TC_ENABLE_PIV_CARD_CERTIFICATE_VALIDATION)
#if TC_ENABLE_PIV_CARD_CERTIFICATE_VALIDATION && !TC_ENABLE_PIV_CARD_CHECK &&                      \
    (!TC_ENABLE_PIV_CERTIFICATE_IDENTITY || !TC_ENABLE_CMS_VALIDATION || !TC_ENABLE_X509_PATH)
#error                                                                                             \
    "Retained card certificate validation requires PIV certificate identity, CMS validation and X.509 paths"
#endif
#ifndef TC_ENABLE_PIV_CARD_REPORT
#define TC_ENABLE_PIV_CARD_REPORT TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#if TC_ENABLE_PIV_CARD_REPORT != 0 && TC_ENABLE_PIV_CARD_REPORT != 1
#error "TC_ENABLE_PIV_CARD_REPORT must be 0 or 1"
#endif
#define TC_PIV_NEEDS_CARD_REPORT (TC_ENABLE_PIV_CARD_CHECK || TC_ENABLE_PIV_CARD_REPORT)
#define TC_PIV_NEEDS_CARD_CHUID_PROFILE                                                            \
  (TC_ENABLE_PIV_CARD_CHECK || (TC_ENABLE_PIV_CARD_REPORT && TC_ENABLE_PIV_CHUID))
#ifndef TC_ENABLE_PIV_CARD_CRL_TARGETS
#define TC_ENABLE_PIV_CARD_CRL_TARGETS TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#if TC_ENABLE_PIV_CARD_CRL_TARGETS != 0 && TC_ENABLE_PIV_CARD_CRL_TARGETS != 1
#error "TC_ENABLE_PIV_CARD_CRL_TARGETS must be 0 or 1"
#endif
#define TC_PIV_NEEDS_CARD_CRL_TARGETS (TC_ENABLE_PIV_CARD_CHECK || TC_ENABLE_PIV_CARD_CRL_TARGETS)
#if TC_ENABLE_PIV_CARD_CRL_TARGETS && !TC_ENABLE_PIV_CARD_CHECK
#if !TC_PIV_NEEDS_INVENTORY || !TC_X509_NEEDS_CERTIFICATE || !TC_ENABLE_CMS_SIGNED_DATA_BER ||     \
    !TC_PIV_NEEDS_CBEFF_READ || !TC_PIV_NEEDS_SECURITY || !TC_PIV_EXPOSE_CERTIFICATE_DECODE ||     \
    !TC_PIV_ENABLE_CERTIFICATE_SM_SIGNER || !TC_ENABLE_PIV_CHUID
#error                                                                                             \
    "Card CRL targets require inventory, X.509, CMS BER, CBEFF, Security Object, certificate decoding and CHUID readers"
#endif
#if (TC_ENABLE_PIV_CATALOG || TC_PIV_INVENTORY_ENABLE_PIV) &&                                      \
    (!TC_PIV_ENABLE_CERTIFICATE_SLOT || !TC_PIV_CHUID_ENABLE_PIV)
#error "PIV CRL targets require PIV certificate slot and CHUID readers"
#endif
#if ((TC_ENABLE_PIV_CATALOG && TC_ENABLE_TWIC) || TC_PIV_INVENTORY_ENABLE_TWIC_LEGACY ||           \
     TC_PIV_INVENTORY_ENABLE_TWIC_NEXGEN) &&                                                       \
    (!TC_PIV_ENABLE_CERTIFICATE_TWIC || !TC_PIV_CHUID_ENABLE_TWIC_SIGNED)
#error "TWIC CRL targets require TWIC certificate and signed CHUID readers"
#endif
#endif
#if TC_ENABLE_PIV_CARD_CHECK &&                                                                    \
    (!TC_ENABLE_CREDENTIAL || !TC_ENABLE_PIV_CATALOG || !TC_ENABLE_X509_PATH ||                    \
     !TC_ENABLE_X509_REVOCATION || !TC_ENABLE_GZIP)
#error                                                                                             \
    "The PIV card check requires credentials, the PIV catalog, X.509 paths and revocation, and GZIP"
#endif
#if TC_ENABLE_TWIC_NEXGEN_KEY_PROOF && !TC_ENABLE_TWIC
#error "Strict TWIC NEXGEN key proofs require TWIC"
#endif
#if TC_ENABLE_TWIC_NEXGEN_KEY_PROOF && !TC_TWIC_NEXGEN_KEY_PROOF_ECDSA_P384 &&                     \
    !TC_TWIC_NEXGEN_KEY_PROOF_PADDING
#error "Strict TWIC NEXGEN key proofs require at least one proof algorithm"
#endif
#if TC_ENABLE_TWIC_NEXGEN_KEY_PROOF && TC_TWIC_NEXGEN_KEY_PROOF_ECDSA_P384 &&                      \
    (!TC_ENABLE_SHA384 || !TC_KEY_CHALLENGE_ENABLE_ECDSA)
#error "TWIC NEXGEN P-384 key proofs require SHA-384 and ECDSA challenges"
#endif
#if TC_ENABLE_TWIC_NEXGEN_KEY_PROOF && TC_TWIC_NEXGEN_KEY_PROOF_PADDING &&                         \
    (!TC_ENABLE_SHA256 || !(TC_KEY_CHALLENGE_RSA_WIDTHS & 2u))
#error "TWIC NEXGEN RSA key proofs require SHA-256 and RSA-2048 challenge encoding"
#endif

#endif
