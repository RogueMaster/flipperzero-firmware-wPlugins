/*
 * SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
/* TLV and DER primitives, CVC readers and X.509 operations.
 * Configuration: docs/configuration.md. Contracts: docs/api.md. */
#ifndef TINY_CRYPTO_CONFIG_RESOLVING
#include "config.h"
#else

/* TLV framing is independent of the cryptographic algorithms. DER adds typed
 * value checks. BER and incremental entry points are optional. Parser bounds
 * checks are always on. */
#ifndef TC_ENABLE_TLV
#define TC_ENABLE_TLV TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_ENABLE_DER
#define TC_ENABLE_DER TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
/* Individual DER interfaces. Typed object readers retain their private
 * dependencies. */
#define TC_DER_OP_INTEGER (1UL << 0)
#define TC_DER_OP_POSITIVE_INTEGER (1UL << 1)
#define TC_DER_OP_INTEGER_CONTENTS (1UL << 2)
#define TC_DER_OP_UINT32 (1UL << 3)
#define TC_DER_OP_UINT32_CONTENTS (1UL << 4)
#define TC_DER_OP_BIT_STRING (1UL << 5)
#define TC_DER_OP_OID (1UL << 6)
#define TC_DER_OP_OID_CONTENTS (1UL << 7)
#define TC_DER_OP_BOOLEAN (1UL << 8)
#define TC_DER_OP_NULL (1UL << 9)
#define TC_DER_OP_SEQUENCE (1UL << 10)
#define TC_DER_OP_SET (1UL << 11)
#define TC_DER_OP_ALGORITHM_IDENTIFIER (1UL << 12)
#define TC_DER_OP_SUBJECT_PUBLIC_KEY (1UL << 13)
#define TC_DER_OP_PRIVATE_KEY_INFO (1UL << 14)
#define TC_DER_OP_RSA_PUBLIC (1UL << 15)
#define TC_DER_OP_RSA_PRIVATE (1UL << 16)
#define TC_DER_OP_ECDSA_SIGNATURE (1UL << 17)
#define TC_DER_OP_RSA_KEY_READ (1UL << 18)
#define TC_DER_OP_RSA_KEY_SIGNATURE_CHECK (1UL << 19)
#define TC_DER_OP_ALL ((1UL << 20) - 1)
#ifndef TC_DER_OPERATIONS
#define TC_DER_OPERATIONS TC_DER_OP_ALL
#endif
#if (TC_DER_OPERATIONS & ~TC_DER_OP_ALL) ||                                                        \
    (!TC_ENABLE_DER && TC_DER_OPERATIONS && TC_DER_OPERATIONS != TC_DER_OP_ALL)
#error "Invalid DER operation selection or DER support is disabled"
#endif
#ifndef TC_ENABLE_EAC_CVC
#define TC_ENABLE_EAC_CVC TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#if TC_ENABLE_EAC_CVC != 0 && TC_ENABLE_EAC_CVC != 1
#error "TC_ENABLE_EAC_CVC must be 0 or 1"
#endif
#ifndef TC_ENABLE_EAC_CVC_READ
#define TC_ENABLE_EAC_CVC_READ TC_ENABLE_EAC_CVC
#endif
#ifndef TC_ENABLE_EAC_CVC_PUBLIC_KEY
#define TC_ENABLE_EAC_CVC_PUBLIC_KEY TC_ENABLE_EAC_CVC
#endif
#ifndef TC_ENABLE_EAC_CVC_EXTENSIONS
#define TC_ENABLE_EAC_CVC_EXTENSIONS TC_ENABLE_EAC_CVC
#endif
#ifndef TC_ENABLE_EAC_CVC_CHECK_ENCODING
#define TC_ENABLE_EAC_CVC_CHECK_ENCODING TC_ENABLE_EAC_CVC
#endif
#if (TC_ENABLE_EAC_CVC_READ != 0 && TC_ENABLE_EAC_CVC_READ != 1) ||                                \
    (TC_ENABLE_EAC_CVC_PUBLIC_KEY != 0 && TC_ENABLE_EAC_CVC_PUBLIC_KEY != 1) ||                    \
    (TC_ENABLE_EAC_CVC_EXTENSIONS != 0 && TC_ENABLE_EAC_CVC_EXTENSIONS != 1) ||                    \
    (TC_ENABLE_EAC_CVC_CHECK_ENCODING != 0 && TC_ENABLE_EAC_CVC_CHECK_ENCODING != 1)
#error "EAC CVC operation switches must be 0 or 1"
#endif
#define TC_EAC_CVC_NEEDS_PARSING                                                                   \
  (TC_ENABLE_EAC_CVC_READ || TC_ENABLE_EAC_CVC_PUBLIC_KEY || TC_ENABLE_EAC_CVC_EXTENSIONS)
#if TC_EAC_CVC_NEEDS_PARSING && !TC_ENABLE_DER
#error "EAC CVC parsing requires TC_ENABLE_DER"
#endif
#ifndef TC_ENABLE_PIV_CVC
#define TC_ENABLE_PIV_CVC TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#if TC_ENABLE_PIV_CVC != 0 && TC_ENABLE_PIV_CVC != 1
#error "TC_ENABLE_PIV_CVC must be 0 or 1"
#endif
#if TC_ENABLE_PIV_CVC && !TC_ENABLE_DER
#error "PIV CVC parsing requires DER"
#endif
#ifndef TC_ENABLE_PIV_CVC_VERIFY_P256
#define TC_ENABLE_PIV_CVC_VERIFY_P256 TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#ifndef TC_ENABLE_PIV_CVC_VERIFY_P384
#define TC_ENABLE_PIV_CVC_VERIFY_P384 TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#ifndef TC_ENABLE_PIV_CVC_VERIFY_INTERMEDIATE
#define TC_ENABLE_PIV_CVC_VERIFY_INTERMEDIATE TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#if (TC_ENABLE_PIV_CVC_VERIFY_P256 != 0 && TC_ENABLE_PIV_CVC_VERIFY_P256 != 1) ||                  \
    (TC_ENABLE_PIV_CVC_VERIFY_P384 != 0 && TC_ENABLE_PIV_CVC_VERIFY_P384 != 1) ||                  \
    (TC_ENABLE_PIV_CVC_VERIFY_INTERMEDIATE != 0 && TC_ENABLE_PIV_CVC_VERIFY_INTERMEDIATE != 1)
#error "PIV CVC verification switches must be 0 or 1"
#endif
#define TC_PIV_CVC_VERIFY_BUNDLE (TC_ENABLE_PIV_CVC && TC_ENABLE_X509)
#define TC_PIV_CVC_VERIFY_STANDALONE                                                               \
  (TC_ENABLE_PIV_CVC_VERIFY_P256 || TC_ENABLE_PIV_CVC_VERIFY_P384)
#define TC_PIV_CVC_NEEDS_VERIFY (TC_PIV_CVC_VERIFY_BUNDLE || TC_PIV_CVC_VERIFY_STANDALONE)
#define TC_PIV_CVC_VERIFY_HAS_P256                                                                 \
  (TC_PIV_CVC_VERIFY_STANDALONE ? TC_ENABLE_PIV_CVC_VERIFY_P256 : TC_PIV_CVC_VERIFY_BUNDLE)
#define TC_PIV_CVC_VERIFY_HAS_P384                                                                 \
  (TC_PIV_CVC_VERIFY_STANDALONE ? TC_ENABLE_PIV_CVC_VERIFY_P384 : TC_PIV_CVC_VERIFY_BUNDLE)
#define TC_PIV_CVC_NEEDS_READ (TC_ENABLE_PIV_CVC || TC_PIV_CVC_NEEDS_VERIFY)
#define TC_PIV_CVC_NEEDS_INTERMEDIATE                                                              \
  (TC_ENABLE_PIV_CVC_VERIFY_INTERMEDIATE ||                                                        \
   (!TC_PIV_CVC_VERIFY_STANDALONE && TC_PIV_CVC_VERIFY_BUNDLE && TC_ENABLE_SHA1))
#ifndef TC_ENABLE_X509
#define TC_ENABLE_X509 TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#if TC_ENABLE_X509 != 0 && TC_ENABLE_X509 != 1
#error "TC_ENABLE_X509 must be 0 or 1"
#endif
#if TC_ENABLE_X509 && !TC_ENABLE_DER
#error "X.509 parsing requires DER"
#endif
#ifndef TC_ENABLE_X509_CERTIFICATE
#define TC_ENABLE_X509_CERTIFICATE TC_ENABLE_X509
#endif
#if TC_ENABLE_X509_CERTIFICATE != 0 && TC_ENABLE_X509_CERTIFICATE != 1
#error "TC_ENABLE_X509_CERTIFICATE must be 0 or 1"
#endif
#if TC_ENABLE_X509_CERTIFICATE && !TC_ENABLE_DER
#error "X.509 certificate parsing requires DER"
#endif
#if TC_PIV_CVC_VERIFY_STANDALONE && (!TC_ENABLE_X509_CERTIFICATE || !TC_ENABLE_TLV)
#error "PIV CVC verification requires the X.509 certificate reader and TLV"
#endif
#if TC_ENABLE_PIV_CVC_VERIFY_INTERMEDIATE && (!TC_PIV_CVC_NEEDS_VERIFY || !TC_ENABLE_SHA1)
#error "PIV CVC intermediate verification requires a CVC verifier and SHA-1"
#endif
#ifndef TC_X509_EXPOSE_CERTIFICATE_READ
#define TC_X509_EXPOSE_CERTIFICATE_READ TC_ENABLE_X509_CERTIFICATE
#endif
#if (TC_X509_EXPOSE_CERTIFICATE_READ != 0 && TC_X509_EXPOSE_CERTIFICATE_READ != 1) ||              \
    (TC_X509_EXPOSE_CERTIFICATE_READ && !TC_ENABLE_X509_CERTIFICATE)
#error "Public X.509 certificate parsing requires the certificate reader"
#endif
#ifndef TC_ENABLE_TRUST_ANCHOR_FORMAT
#define TC_ENABLE_TRUST_ANCHOR_FORMAT TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_ENABLE_X509_ANCHOR_CONVERSION
#define TC_ENABLE_X509_ANCHOR_CONVERSION TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#ifndef TC_ENABLE_X509_STORE_SNAPSHOT
#define TC_ENABLE_X509_STORE_SNAPSHOT TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#if TC_ENABLE_X509_STORE_SNAPSHOT != 0 && TC_ENABLE_X509_STORE_SNAPSHOT != 1
#error "X.509 snapshot store switch must be 0 or 1"
#endif
#define TC_X509_NEEDS_STORE_SNAPSHOT (TC_ENABLE_X509_PATH || TC_ENABLE_X509_STORE_SNAPSHOT)
#ifndef TC_ENABLE_X509_PATH_VALIDATE
#define TC_ENABLE_X509_PATH_VALIDATE TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#if TC_ENABLE_X509_PATH_VALIDATE != 0 && TC_ENABLE_X509_PATH_VALIDATE != 1
#error "TC_ENABLE_X509_PATH_VALIDATE must be 0 or 1"
#endif
#if TC_ENABLE_X509_PATH_VALIDATE && !TC_ENABLE_DER
#error "Standalone X.509 path validation requires DER"
#endif
#ifndef TC_ENABLE_X509_PATH_DISCOVER
#define TC_ENABLE_X509_PATH_DISCOVER TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#if TC_ENABLE_X509_PATH_DISCOVER != 0 && TC_ENABLE_X509_PATH_DISCOVER != 1
#error "TC_ENABLE_X509_PATH_DISCOVER must be 0 or 1"
#endif
#if TC_ENABLE_X509_PATH_DISCOVER && !TC_ENABLE_DER
#error "Standalone X.509 path discovery requires DER"
#endif
#ifndef TC_ENABLE_X509_PATH_DISCOVER_SOURCE
#define TC_ENABLE_X509_PATH_DISCOVER_SOURCE TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#if TC_ENABLE_X509_PATH_DISCOVER_SOURCE != 0 && TC_ENABLE_X509_PATH_DISCOVER_SOURCE != 1
#error "TC_ENABLE_X509_PATH_DISCOVER_SOURCE must be 0 or 1"
#endif
#if TC_ENABLE_X509_PATH_DISCOVER_SOURCE && !TC_ENABLE_DER
#error "X.509 path discovery from callbacks requires DER"
#endif
#ifndef TC_ENABLE_X509_OCSP_VERIFY
#define TC_ENABLE_X509_OCSP_VERIFY TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#ifndef TC_ENABLE_X509_OCSP_REQUEST_FROM_CERTIFICATE
#define TC_ENABLE_X509_OCSP_REQUEST_FROM_CERTIFICATE TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#ifndef TC_ENABLE_CMS_SIGNER_PATH
#define TC_ENABLE_CMS_SIGNER_PATH TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#ifndef TC_ENABLE_CMS_VALIDATION
#define TC_ENABLE_CMS_VALIDATION TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_ENABLE_VALIDATION_WORKSPACE
#define TC_ENABLE_VALIDATION_WORKSPACE TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#if TC_ENABLE_VALIDATION_WORKSPACE != 0 && TC_ENABLE_VALIDATION_WORKSPACE != 1
#error "TC_ENABLE_VALIDATION_WORKSPACE must be 0 or 1"
#endif
#define TC_VALIDATION_NEEDS_WORKSPACE (TC_ENABLE_CMS_VALIDATION || TC_ENABLE_VALIDATION_WORKSPACE)
#if TC_ENABLE_CMS_SIGNER_PATH != 0 && TC_ENABLE_CMS_SIGNER_PATH != 1
#error "CMS signer path switch must be 0 or 1"
#endif
#if TC_ENABLE_CMS_SIGNER_PATH && (!TC_ENABLE_DER || !TC_ENABLE_TLV)
#error "CMS signer path requires DER and TLV"
#endif
#ifndef TC_ENABLE_CMS_SIGNED_DATA_PATH
#define TC_ENABLE_CMS_SIGNED_DATA_PATH TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#if TC_ENABLE_CMS_SIGNED_DATA_PATH != 0 && TC_ENABLE_CMS_SIGNED_DATA_PATH != 1
#error "CMS SignedData path switch must be 0 or 1"
#endif
#if TC_ENABLE_CMS_SIGNED_DATA_PATH && (!TC_ENABLE_DER || !TC_ENABLE_TLV)
#error "CMS SignedData path requires DER and TLV"
#endif
#define TC_CMS_HAS_STANDALONE_SIGNER_PATH                                                          \
  (TC_ENABLE_CMS_SIGNER_PATH || TC_ENABLE_CMS_SIGNED_DATA_PATH)
#define TC_CMS_NEEDS_SIGNER_PATH (TC_ENABLE_CMS_VALIDATION || TC_CMS_HAS_STANDALONE_SIGNER_PATH)
#define TC_X509_EXPOSE_PATH_SEARCH                                                                 \
  (TC_ENABLE_X509_PATH || TC_ENABLE_X509_PATH_DISCOVER || TC_ENABLE_X509_PATH_DISCOVER_SOURCE)
#define TC_X509_NEEDS_PATH_SEARCH (TC_X509_EXPOSE_PATH_SEARCH || TC_CMS_HAS_STANDALONE_SIGNER_PATH)
#define TC_X509_EXPOSE_ARRAY_SOURCE (TC_ENABLE_X509_PATH_DISCOVER || TC_X509_NEEDS_STORE_SNAPSHOT)
#define TC_X509_NEEDS_ARRAY_SOURCE                                                                 \
  (TC_X509_EXPOSE_ARRAY_SOURCE || TC_ENABLE_X509_OCSP_VERIFY || TC_CMS_HAS_STANDALONE_SIGNER_PATH)
#define TC_X509_NEEDS_PATH                                                                         \
  (TC_X509_NEEDS_PATH_SEARCH || TC_ENABLE_X509_PATH_VALIDATE || TC_ENABLE_X509_OCSP_VERIFY)
#define TC_X509_NEEDS_PATH_WORKSPACE                                                               \
  (TC_X509_NEEDS_PATH || TC_ENABLE_X509_OCSP_REQUEST_FROM_CERTIFICATE)
#if TC_ENABLE_X509_ANCHOR_CONVERSION != 0 && TC_ENABLE_X509_ANCHOR_CONVERSION != 1
#error "TC_ENABLE_X509_ANCHOR_CONVERSION must be 0 or 1"
#endif
#if (TC_ENABLE_TRUST_ANCHOR_FORMAT || TC_ENABLE_X509_ANCHOR_CONVERSION) && !TC_ENABLE_DER
#error "X.509 trust anchor parsing and conversion require DER"
#endif
#define TC_X509_NEEDS_ANCHOR_CONTROLS                                                              \
  (TC_X509_NEEDS_PATH || TC_ENABLE_TRUST_ANCHOR_FORMAT || TC_ENABLE_X509_ANCHOR_CONVERSION)
#define TC_X509_NEEDS_CERTIFICATE                                                                  \
  (TC_ENABLE_X509 || TC_ENABLE_X509_CERTIFICATE || TC_ENABLE_TRUST_ANCHOR_FORMAT ||                \
   TC_ENABLE_X509_ANCHOR_CONVERSION || TC_X509_NEEDS_PATH ||                                       \
   TC_ENABLE_X509_OCSP_REQUEST_FROM_CERTIFICATE || TC_ENABLE_PIV_CERTIFICATE_IDENTITY)

/* Set to 0 to compare only ASCII directory strings and omit Unicode tables. */
#ifndef TC_X509_NAME_UNICODE
#define TC_X509_NAME_UNICODE 1
#endif
#if TC_X509_NAME_UNICODE != 0 && TC_X509_NAME_UNICODE != 1
#error "TC_X509_NAME_UNICODE must be 0 or 1"
#endif
#ifndef TC_ENABLE_X509_NAMES
#define TC_ENABLE_X509_NAMES TC_ENABLE_X509
#endif
#if TC_ENABLE_X509_NAMES != 0 && TC_ENABLE_X509_NAMES != 1
#error "TC_ENABLE_X509_NAMES must be 0 or 1"
#endif
#if TC_ENABLE_X509_NAMES && !TC_ENABLE_DER
#error "X.509 name processing requires DER"
#endif
#define TC_X509_NAME_OP_DISTINGUISHED_READ (1u << 0)
#define TC_X509_NAME_OP_GENERAL_READ (1u << 1)
#define TC_X509_NAME_OP_GENERAL_CONTENTS_READ (1u << 2)
#define TC_X509_NAME_OP_SUBTREE_READ (1u << 3)
#define TC_X509_NAME_OP_EQUAL (1u << 4)
#define TC_X509_NAME_OP_WITHIN (1u << 5)
#define TC_X509_NAME_OP_GENERAL_WITHIN (1u << 6)
#define TC_X509_NAME_OP_CONSTRAINTS_CHECK (1u << 7)
#define TC_X509_NAME_OP_ALL 255u
#ifndef TC_X509_NAME_OPERATIONS
#define TC_X509_NAME_OPERATIONS TC_X509_NAME_OP_ALL
#endif
#if TC_X509_NAME_OPERATIONS < 0 || TC_X509_NAME_OPERATIONS > TC_X509_NAME_OP_ALL
#error "Invalid X.509 name operation mask"
#endif
#define TC_X509_NAME_SELECTED(op)                                                                  \
  (TC_ENABLE_X509 || (TC_ENABLE_X509_NAMES && (TC_X509_NAME_OPERATIONS & TC_X509_NAME_OP_##op)))
#define TC_X509_NEEDS_GENERAL_READER                                                               \
  (TC_X509_NEEDS_CERTIFICATE || TC_X509_NEEDS_CRL_EXTENSIONS ||                                    \
   TC_X509_NAME_SELECTED(GENERAL_READ) || TC_X509_NAME_SELECTED(GENERAL_CONTENTS_READ) ||          \
   TC_X509_NAME_SELECTED(SUBTREE_READ) || TC_X509_NAME_SELECTED(CONSTRAINTS_CHECK))
#define TC_X509_NAME_NEEDS_MATCH                                                                   \
  (TC_X509_NAME_SELECTED(GENERAL_WITHIN) || TC_X509_NAME_SELECTED(CONSTRAINTS_CHECK) ||            \
   TC_X509_NEEDS_PATH)
#define TC_X509_NAME_NEEDS_COMPARE                                                                 \
  (TC_X509_NAME_SELECTED(EQUAL) || TC_X509_NAME_SELECTED(WITHIN) || TC_X509_NAME_NEEDS_MATCH ||    \
   TC_X509_NEEDS_CRL_PREPARE || TC_ENABLE_X509_OCSP_REQUEST_FROM_CERTIFICATE)

#ifndef TC_ENABLE_X509_PUBLIC_KEY
#define TC_ENABLE_X509_PUBLIC_KEY TC_ENABLE_X509
#endif
#if TC_ENABLE_X509_PUBLIC_KEY != 0 && TC_ENABLE_X509_PUBLIC_KEY != 1
#error "TC_ENABLE_X509_PUBLIC_KEY must be 0 or 1"
#endif
#if TC_ENABLE_X509_PUBLIC_KEY && !TC_ENABLE_DER
#error "X.509 public-key parsing requires DER"
#endif
#define TC_X509_KEY_TYPE_RSA (1u << 0)
#define TC_X509_KEY_TYPE_RSA_PSS (1u << 1)
#define TC_X509_KEY_TYPE_EC (1u << 2)
#define TC_X509_KEY_TYPE_DSA (1u << 3)
#define TC_X509_KEY_TYPE_ED25519 (1u << 4)
#define TC_X509_KEY_TYPE_ED448 (1u << 5)
#define TC_X509_KEY_TYPE_X25519 (1u << 6)
#define TC_X509_KEY_TYPE_X448 (1u << 7)
#define TC_X509_KEY_TYPE_UNKNOWN (1u << 8)
#define TC_X509_KEY_TYPE_ALL 511u
#ifndef TC_X509_PUBLIC_KEY_TYPES
#define TC_X509_PUBLIC_KEY_TYPES TC_X509_KEY_TYPE_ALL
#endif
#if TC_X509_PUBLIC_KEY_TYPES < 0 || TC_X509_PUBLIC_KEY_TYPES > TC_X509_KEY_TYPE_ALL
#error "Invalid X.509 public-key type mask"
#endif
#define TC_X509_KEY_NEEDED(type)                                                                   \
  (TC_X509_NEEDS_CERTIFICATE ||                                                                    \
   (TC_ENABLE_X509_PUBLIC_KEY && (TC_X509_PUBLIC_KEY_TYPES & TC_X509_KEY_TYPE_##type)))
#ifndef TC_ENABLE_X509_EXTENSIONS
#define TC_ENABLE_X509_EXTENSIONS TC_ENABLE_X509
#endif
#if TC_ENABLE_X509_EXTENSIONS != 0 && TC_ENABLE_X509_EXTENSIONS != 1
#error "TC_ENABLE_X509_EXTENSIONS must be 0 or 1"
#endif
#if TC_ENABLE_X509_EXTENSIONS && !TC_ENABLE_DER
#error "X.509 extension parsing requires DER"
#endif
#define TC_X509_EXT_OP_SUBJECT_KEY_ID (1u << 0)
#define TC_X509_EXT_OP_AUTHORITY_KEY_ID (1u << 1)
#define TC_X509_EXT_OP_ITERATE (1u << 2)
#define TC_X509_EXT_OP_NAME_CONSTRAINTS (1u << 3)
#define TC_X509_EXT_OP_POLICY_MAPPINGS (1u << 4)
#define TC_X509_EXT_OP_POLICIES (1u << 5)
#define TC_X509_EXT_OP_POLICY_QUALIFIERS (1u << 6)
#define TC_X509_EXT_OP_BASIC_CONSTRAINTS (1u << 7)
#define TC_X509_EXT_OP_KEY_USAGE (1u << 8)
#define TC_X509_EXT_OP_EXTENDED_KEY_USAGE (1u << 9)
#define TC_X509_EXT_OP_POLICY_CONSTRAINTS (1u << 10)
#define TC_X509_EXT_OP_ALL 2047u
#ifndef TC_X509_EXTENSION_OPERATIONS
#define TC_X509_EXTENSION_OPERATIONS TC_X509_EXT_OP_ALL
#endif
#if TC_X509_EXTENSION_OPERATIONS < 0 || TC_X509_EXTENSION_OPERATIONS > TC_X509_EXT_OP_ALL
#error "Invalid X.509 extension operation mask"
#endif
#define TC_X509_EXT_SELECTED(op)                                                                   \
  (TC_ENABLE_X509_EXTENSIONS && (TC_X509_EXTENSION_OPERATIONS & TC_X509_EXT_OP_##op))

#ifndef TC_ENABLE_X509_SIGNATURE
#define TC_ENABLE_X509_SIGNATURE TC_ENABLE_X509
#endif
#if TC_ENABLE_X509_SIGNATURE != 0 && TC_ENABLE_X509_SIGNATURE != 1
#error "TC_ENABLE_X509_SIGNATURE must be 0 or 1"
#endif
#define TC_X509_SIG_OP_CERTIFICATE (1u << 0)
#define TC_X509_SIG_OP_MESSAGE (1u << 1)
#define TC_X509_SIG_OP_DIGEST (1u << 2)
#define TC_X509_SIG_OP_ALL 7u
#ifndef TC_X509_SIGNATURE_OPERATIONS
#define TC_X509_SIGNATURE_OPERATIONS TC_X509_SIG_OP_ALL
#endif
#if TC_X509_SIGNATURE_OPERATIONS < 0 || TC_X509_SIGNATURE_OPERATIONS > TC_X509_SIG_OP_ALL
#error "Invalid X.509 signature operation mask"
#endif
#define TC_X509_SIG_SELECTED(op)                                                                   \
  (TC_ENABLE_X509_SIGNATURE && (TC_X509_SIGNATURE_OPERATIONS & TC_X509_SIG_OP_##op))

#ifndef TC_ENABLE_X509_NATIVE_PROVIDER
#define TC_ENABLE_X509_NATIVE_PROVIDER TC_ENABLE_X509
#endif
#if TC_ENABLE_X509_NATIVE_PROVIDER != 0 && TC_ENABLE_X509_NATIVE_PROVIDER != 1
#error "TC_ENABLE_X509_NATIVE_PROVIDER must be 0 or 1"
#endif
#if TC_ENABLE_X509_NATIVE_PROVIDER && !TC_ENABLE_DER
#error "X.509 native signature verification requires DER"
#endif
#define TC_X509_NATIVE_OP_MESSAGE (1u << 0)
#define TC_X509_NATIVE_OP_DIGEST (1u << 1)
#define TC_X509_NATIVE_OP_ALL 3u
#ifndef TC_X509_NATIVE_OPERATIONS
#define TC_X509_NATIVE_OPERATIONS TC_X509_NATIVE_OP_ALL
#endif
#if TC_X509_NATIVE_OPERATIONS < 0 || TC_X509_NATIVE_OPERATIONS > TC_X509_NATIVE_OP_ALL
#error "Invalid X.509 native provider operation mask"
#endif
#define TC_X509_NATIVE_SELECTED(op)                                                                \
  (TC_ENABLE_X509_NATIVE_PROVIDER && (TC_X509_NATIVE_OPERATIONS & TC_X509_NATIVE_OP_##op))
#define TC_X509_NATIVE_RSA_PSS                                                                     \
  (TC_ENABLE_X509_NATIVE_PROVIDER && TC_X509_NATIVE_OPERATIONS &&                                  \
   (TC_RSA_ENABLE_USE || TC_RSA_PSS_VERIFY_MASK))

#ifndef TC_ENABLE_X509_TIME
#define TC_ENABLE_X509_TIME TC_ENABLE_X509
#endif
#if TC_ENABLE_X509_TIME != 0 && TC_ENABLE_X509_TIME != 1
#error "TC_ENABLE_X509_TIME must be 0 or 1"
#endif
#define TC_X509_TIME_OP_CHECK (1u << 0)
#define TC_X509_TIME_OP_COMPARE (1u << 1)
#define TC_X509_TIME_OP_UNIX (1u << 2)
#define TC_X509_TIME_OP_VALID_AT (1u << 3)
#define TC_X509_TIME_OP_ALL 15u
#ifndef TC_X509_TIME_OPERATIONS
#define TC_X509_TIME_OPERATIONS TC_X509_TIME_OP_ALL
#endif
#if TC_X509_TIME_OPERATIONS < 0 || TC_X509_TIME_OPERATIONS > TC_X509_TIME_OP_ALL
#error "Invalid X.509 calendar operation mask"
#endif
#define TC_X509_TIME_SELECTED(op)                                                                  \
  (TC_ENABLE_X509_TIME && (TC_X509_TIME_OPERATIONS & TC_X509_TIME_OP_##op))

#endif
