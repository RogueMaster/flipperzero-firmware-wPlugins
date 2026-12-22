/*
 * SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
/* CMS, PIV and LDS object processing.
 * Configuration: docs/configuration.md. Contracts: docs/api.md. */
#ifndef TINY_CRYPTO_CONFIG_RESOLVING
#include "config.h"
#else

#ifndef TC_ENABLE_CMS
#define TC_ENABLE_CMS TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_ENABLE_CMS_SIGNED_DATA_DER
#define TC_ENABLE_CMS_SIGNED_DATA_DER TC_ENABLE_CMS
#endif
#ifndef TC_ENABLE_CMS_SIGNED_DATA_BER
#define TC_ENABLE_CMS_SIGNED_DATA_BER TC_ENABLE_CMS
#endif
#ifndef TC_ENABLE_CMS_SIGNERS_DER
#define TC_ENABLE_CMS_SIGNERS_DER TC_ENABLE_CMS
#endif
#ifndef TC_ENABLE_CMS_SIGNERS_BER
#define TC_ENABLE_CMS_SIGNERS_BER TC_ENABLE_CMS
#endif
#ifndef TC_ENABLE_CMS_SIGNER_VERIFY_DIGEST
#define TC_ENABLE_CMS_SIGNER_VERIFY_DIGEST TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#ifndef TC_ENABLE_CMS_SIGNER_VERIFY_CONTENT
#define TC_ENABLE_CMS_SIGNER_VERIFY_CONTENT TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#if (TC_ENABLE_CMS_SIGNER_VERIFY_DIGEST != 0 && TC_ENABLE_CMS_SIGNER_VERIFY_DIGEST != 1) ||        \
    (TC_ENABLE_CMS_SIGNER_VERIFY_CONTENT != 0 && TC_ENABLE_CMS_SIGNER_VERIFY_CONTENT != 1)
#error "CMS signer verification switches must be 0 or 1"
#endif
#define TC_CMS_NEEDS_VERIFY_DIGEST (TC_ENABLE_CMS || TC_ENABLE_CMS_SIGNER_VERIFY_DIGEST)
#define TC_CMS_NEEDS_VERIFY_CONTENT (TC_ENABLE_CMS || TC_ENABLE_CMS_SIGNER_VERIFY_CONTENT)
#define TC_CMS_NEEDS_CHECKED_SIGNER                                                                \
  (TC_CMS_NEEDS_VERIFY_DIGEST || TC_CMS_NEEDS_VERIFY_CONTENT || TC_ENABLE_CMS_SIGNER_PATH)
#define TC_CMS_NEEDS_VERIFY                                                                        \
  (TC_CMS_NEEDS_VERIFY_DIGEST || TC_CMS_NEEDS_VERIFY_CONTENT || TC_CMS_NEEDS_SIGNER_PATH)
#define TC_CMS_VERIFY_ALL_HASHES 32u
#ifndef TC_CMS_VERIFY_DIGEST_HASH_ALGORITHMS
#define TC_CMS_VERIFY_DIGEST_HASH_ALGORITHMS TC_CMS_VERIFY_ALL_HASHES
#endif
#ifndef TC_CMS_VERIFY_CONTENT_HASH_ALGORITHMS
#define TC_CMS_VERIFY_CONTENT_HASH_ALGORITHMS TC_CMS_VERIFY_ALL_HASHES
#endif
#ifndef TC_CMS_SIGNER_PATH_HASH_ALGORITHMS
#define TC_CMS_SIGNER_PATH_HASH_ALGORITHMS TC_CMS_VERIFY_ALL_HASHES
#endif
#ifndef TC_CMS_SIGNED_DATA_PATH_HASH_ALGORITHMS
#define TC_CMS_SIGNED_DATA_PATH_HASH_ALGORITHMS TC_CMS_VERIFY_ALL_HASHES
#endif
#define TC_CMS_VERIFY_HASH_PROVIDERS                                                               \
  ((TC_ENABLE_SHA1 * 1u) | (TC_ENABLE_SHA224 * 2u) | (TC_ENABLE_SHA256 * 4u) |                     \
   (TC_ENABLE_SHA384 * 8u) | (TC_ENABLE_SHA512 * 16u))
#if (TC_CMS_VERIFY_DIGEST_HASH_ALGORITHMS != TC_CMS_VERIFY_ALL_HASHES &&                           \
     (TC_CMS_VERIFY_DIGEST_HASH_ALGORITHMS & ~TC_CMS_VERIFY_HASH_PROVIDERS)) ||                    \
    (TC_CMS_VERIFY_CONTENT_HASH_ALGORITHMS != TC_CMS_VERIFY_ALL_HASHES &&                          \
     (TC_CMS_VERIFY_CONTENT_HASH_ALGORITHMS & ~TC_CMS_VERIFY_HASH_PROVIDERS)) ||                   \
    (TC_CMS_SIGNER_PATH_HASH_ALGORITHMS != TC_CMS_VERIFY_ALL_HASHES &&                             \
     (TC_CMS_SIGNER_PATH_HASH_ALGORITHMS & ~TC_CMS_VERIFY_HASH_PROVIDERS)) ||                      \
    (TC_CMS_SIGNED_DATA_PATH_HASH_ALGORITHMS != TC_CMS_VERIFY_ALL_HASHES &&                        \
     (TC_CMS_SIGNED_DATA_PATH_HASH_ALGORITHMS & ~TC_CMS_VERIFY_HASH_PROVIDERS))
#error "CMS verification hash selection requires the selected hash providers"
#endif
#undef TC_CMS_VERIFY_HASH_PROVIDERS
#define TC_CMS_HAS_STANDALONE_VERIFY                                                               \
  (TC_ENABLE_CMS_SIGNER_VERIFY_DIGEST || TC_ENABLE_CMS_SIGNER_VERIFY_CONTENT ||                    \
   TC_CMS_HAS_STANDALONE_SIGNER_PATH)
#ifndef TC_ENABLE_CMS_ATTRIBUTES_DER
#define TC_ENABLE_CMS_ATTRIBUTES_DER TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#ifndef TC_ENABLE_CMS_ATTRIBUTES_BER
#define TC_ENABLE_CMS_ATTRIBUTES_BER TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#if (TC_ENABLE_CMS_ATTRIBUTES_DER != 0 && TC_ENABLE_CMS_ATTRIBUTES_DER != 1) ||                    \
    (TC_ENABLE_CMS_ATTRIBUTES_BER != 0 && TC_ENABLE_CMS_ATTRIBUTES_BER != 1)
#error "CMS signed-attribute reader switches must be 0 or 1"
#endif
#if (TC_ENABLE_CMS_SIGNED_DATA_DER != 0 && TC_ENABLE_CMS_SIGNED_DATA_DER != 1) ||                  \
    (TC_ENABLE_CMS_SIGNED_DATA_BER != 0 && TC_ENABLE_CMS_SIGNED_DATA_BER != 1)
#error "CMS SignedData reader switches must be 0 or 1"
#endif
#if (TC_ENABLE_CMS_SIGNERS_DER != 0 && TC_ENABLE_CMS_SIGNERS_DER != 1) ||                          \
    (TC_ENABLE_CMS_SIGNERS_BER != 0 && TC_ENABLE_CMS_SIGNERS_BER != 1)
#error "CMS SignerInfo reader switches must be 0 or 1"
#endif
#define TC_CMS_EXPOSE_SIGNED_DATA                                                                  \
  (TC_ENABLE_CMS || TC_ENABLE_CMS_SIGNED_DATA_DER || TC_ENABLE_CMS_SIGNED_DATA_BER)
#ifndef TC_PIV_ENABLE_CMS_CHUID
#define TC_PIV_ENABLE_CMS_CHUID TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#ifndef TC_PIV_ENABLE_CMS_SECURITY
#define TC_PIV_ENABLE_CMS_SECURITY TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#ifndef TC_PIV_ENABLE_CMS_BIOMETRIC
#define TC_PIV_ENABLE_CMS_BIOMETRIC TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#ifndef TC_PIV_CMS_TWIC_OIDS
#define TC_PIV_CMS_TWIC_OIDS TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#if (TC_PIV_ENABLE_CMS_CHUID != 0 && TC_PIV_ENABLE_CMS_CHUID != 1) ||                              \
    (TC_PIV_ENABLE_CMS_BIOMETRIC != 0 && TC_PIV_ENABLE_CMS_BIOMETRIC != 1) ||                      \
    (TC_PIV_ENABLE_CMS_SECURITY != 0 && TC_PIV_ENABLE_CMS_SECURITY != 1) ||                        \
    (TC_PIV_CMS_TWIC_OIDS != 0 && TC_PIV_CMS_TWIC_OIDS != 1)
#error "PIV CMS profile switches must be 0 or 1"
#endif
#define TC_PIV_HAS_STANDALONE_CMS                                                                  \
  (TC_PIV_ENABLE_CMS_CHUID || TC_PIV_ENABLE_CMS_SECURITY || TC_PIV_ENABLE_CMS_BIOMETRIC)
#if TC_PIV_HAS_STANDALONE_CMS && (!TC_ENABLE_DER || !TC_ENABLE_TLV)
#error "PIV CMS envelope readers require DER and TLV"
#endif
#define TC_PIV_NEEDS_CMS (TC_ENABLE_PIV_OBJECTS || TC_PIV_HAS_STANDALONE_CMS)
#define TC_PIV_CMS_NEEDS_TWIC_OIDS (TC_PIV_NEEDS_CMS && (TC_ENABLE_TWIC || TC_PIV_CMS_TWIC_OIDS))
#define TC_CMS_NEEDS_SIGNED_DATA                                                                   \
  (TC_CMS_EXPOSE_SIGNED_DATA || TC_ENABLE_CMS_SIGNED_DATA_PATH || TC_PIV_HAS_STANDALONE_CMS)
#define TC_CMS_EXPOSE_SIGNERS                                                                      \
  (TC_ENABLE_CMS || TC_ENABLE_CMS_SIGNERS_DER || TC_ENABLE_CMS_SIGNERS_BER)
#define TC_CMS_EXPOSE_DIGEST_ALGORITHMS (TC_CMS_EXPOSE_SIGNED_DATA && TC_CMS_EXPOSE_SIGNERS)
#define TC_CMS_NEEDS_DIGEST_SELECTION                                                              \
  (TC_CMS_EXPOSE_DIGEST_ALGORITHMS || TC_ENABLE_CMS_SIGNED_DATA_PATH || TC_PIV_HAS_STANDALONE_CMS)
#define TC_CMS_NEEDS_SIGNERS                                                                       \
  (TC_CMS_NEEDS_SIGNED_DATA || TC_CMS_EXPOSE_SIGNERS || TC_CMS_NEEDS_VERIFY)
#define TC_CMS_HAS_STANDALONE_ATTRIBUTES                                                           \
  (TC_ENABLE_CMS_ATTRIBUTES_DER || TC_ENABLE_CMS_ATTRIBUTES_BER)
#define TC_CMS_EXPOSE_ATTRIBUTES (TC_ENABLE_CMS || TC_CMS_HAS_STANDALONE_ATTRIBUTES)
#define TC_CMS_NEEDS_ATTRIBUTES                                                                    \
  (TC_CMS_EXPOSE_ATTRIBUTES || TC_CMS_NEEDS_VERIFY || TC_PIV_HAS_STANDALONE_CMS)
#define TC_CMS_HAS_TWIC_ATTRIBUTE_OIDS                                                             \
  (TC_ENABLE_TWIC || TC_CMS_HAS_STANDALONE_ATTRIBUTES || TC_CMS_HAS_STANDALONE_VERIFY ||           \
   TC_PIV_CMS_NEEDS_TWIC_OIDS)
#define TC_CMS_NEEDS_TWIC_ATTRIBUTE_OIDS                                                           \
  ((TC_ENABLE_TWIC && TC_ENABLE_PIV_OIDS) || TC_CMS_HAS_STANDALONE_ATTRIBUTES ||                   \
   TC_CMS_HAS_STANDALONE_VERIFY || TC_PIV_CMS_NEEDS_TWIC_OIDS)
#define TC_CMS_NEEDS_READERS (TC_CMS_NEEDS_SIGNERS || TC_CMS_NEEDS_ATTRIBUTES)
#define TC_X509_NEEDS_TREE_NAME                                                                    \
  (TC_ENABLE_X509 || TC_CMS_NEEDS_READERS || TC_X509_NEEDS_CRL_READ || TC_X509_NEEDS_CRL_EXTENSIONS)
#if TC_CMS_NEEDS_READERS && !TC_ENABLE_DER
#error "CMS parsing requires DER helpers"
#endif
#if (TC_ENABLE_CMS_SIGNED_DATA_BER || TC_ENABLE_CMS_SIGNERS_BER ||                                 \
     TC_ENABLE_CMS_ATTRIBUTES_BER) &&                                                              \
    !TC_TLV_ENABLE_BER
#error "The BER CMS readers require BER parsing"
#endif
#ifndef TC_ENABLE_LDS
#define TC_ENABLE_LDS TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_ENABLE_PIV_OBJECTS
#define TC_ENABLE_PIV_OBJECTS TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_ENABLE_PIV_CERTIFICATE_IDENTITY
#define TC_ENABLE_PIV_CERTIFICATE_IDENTITY TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#ifndef TC_ENABLE_TWIC_CERTIFICATE_IDENTITY
#define TC_ENABLE_TWIC_CERTIFICATE_IDENTITY TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#if (TC_ENABLE_PIV_CERTIFICATE_IDENTITY != 0 && TC_ENABLE_PIV_CERTIFICATE_IDENTITY != 1) ||        \
    (TC_ENABLE_TWIC_CERTIFICATE_IDENTITY != 0 && TC_ENABLE_TWIC_CERTIFICATE_IDENTITY != 1)
#error "PIV and TWIC certificate identity switches must be 0 or 1"
#endif
#if TC_ENABLE_PIV_CERTIFICATE_IDENTITY &&                                                          \
    (!TC_ENABLE_DER || !TC_ENABLE_TLV || !TC_ENABLE_FASCN || !TC_ENABLE_PIV_OIDS)
#error "PIV certificate identity checks require DER, TLV, FASC-N and PIV OIDs"
#endif
#if TC_ENABLE_TWIC_CERTIFICATE_IDENTITY &&                                                         \
    (!TC_ENABLE_PIV_CERTIFICATE_IDENTITY || !TC_ENABLE_TWIC_UUID)
#error "TWIC certificate identity checks require PIV certificate identity and TWIC UUIDs"
#endif
#define TC_PIV_NEEDS_CARD_IDENTIFIERS (TC_ENABLE_PIV_OBJECTS || TC_ENABLE_PIV_CERTIFICATE_IDENTITY)
#define TC_PIV_NEEDS_TWIC_IDENTIFIERS                                                              \
  ((TC_ENABLE_TWIC && TC_ENABLE_PIV_OBJECTS) || TC_ENABLE_TWIC_CERTIFICATE_IDENTITY)
#define TC_PIV_NEEDS_CERTIFICATE_IDENTITY                                                          \
  (TC_ENABLE_PIV_CARD_CHECK || TC_ENABLE_PIV_CERTIFICATE_IDENTITY)
#ifndef TC_PIV_ENABLE_CCC
#define TC_PIV_ENABLE_CCC TC_ENABLE_PIV_OBJECTS
#endif
#ifndef TC_PIV_ENABLE_KEY_HISTORY
#define TC_PIV_ENABLE_KEY_HISTORY TC_ENABLE_PIV_OBJECTS
#endif
#ifndef TC_PIV_ENABLE_BIT_GROUP
#define TC_PIV_ENABLE_BIT_GROUP TC_ENABLE_PIV_OBJECTS
#endif
#ifndef TC_PIV_ENABLE_PAIRING_CODE
#define TC_PIV_ENABLE_PAIRING_CODE TC_ENABLE_PIV_OBJECTS
#endif
#if (TC_PIV_ENABLE_CCC != 0 && TC_PIV_ENABLE_CCC != 1) ||                                          \
    (TC_PIV_ENABLE_KEY_HISTORY != 0 && TC_PIV_ENABLE_KEY_HISTORY != 1) ||                          \
    (TC_PIV_ENABLE_BIT_GROUP != 0 && TC_PIV_ENABLE_BIT_GROUP != 1) ||                              \
    (TC_PIV_ENABLE_PAIRING_CODE != 0 && TC_PIV_ENABLE_PAIRING_CODE != 1)
#error "PIV card object reader switches must be 0 or 1"
#endif
#define TC_PIV_NEEDS_OBJECT_CONTAINER                                                              \
  (TC_PIV_ENABLE_CCC || TC_PIV_ENABLE_KEY_HISTORY || TC_PIV_ENABLE_PAIRING_CODE)
#define TC_PIV_NEEDS_BIT_GROUP (TC_PIV_ENABLE_BIT_GROUP || TC_ENABLE_PIV_CARD_CHECK)
#define TC_PIV_NEEDS_CARD_OBJECTS (TC_PIV_NEEDS_OBJECT_CONTAINER || TC_PIV_NEEDS_BIT_GROUP)
#if !TC_ENABLE_TLV && (TC_PIV_NEEDS_OBJECT_CONTAINER || TC_PIV_ENABLE_BIT_GROUP)
#error "PIV card object readers require TC_ENABLE_TLV"
#endif
#ifndef TC_PIV_ENABLE_DISCOVERY
#define TC_PIV_ENABLE_DISCOVERY TC_ENABLE_PIV_OBJECTS
#endif
#ifndef TC_PIV_ENABLE_TWIC_DISCOVERY
#define TC_PIV_ENABLE_TWIC_DISCOVERY TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#ifndef TC_PIV_ENABLE_DISCOVERY_PIN_REFERENCE
#define TC_PIV_ENABLE_DISCOVERY_PIN_REFERENCE TC_ENABLE_PIV_OBJECTS
#endif
#if (TC_PIV_ENABLE_DISCOVERY != 0 && TC_PIV_ENABLE_DISCOVERY != 1) ||                              \
    (TC_PIV_ENABLE_TWIC_DISCOVERY != 0 && TC_PIV_ENABLE_TWIC_DISCOVERY != 1) ||                    \
    (TC_PIV_ENABLE_DISCOVERY_PIN_REFERENCE != 0 && TC_PIV_ENABLE_DISCOVERY_PIN_REFERENCE != 1)
#error "Discovery Object switches must be 0 or 1"
#endif
#define TC_PIV_EXPOSE_DISCOVERY (TC_PIV_ENABLE_DISCOVERY || TC_PIV_ENABLE_TWIC_DISCOVERY)
#define TC_PIV_NEEDS_DISCOVERY_PIV                                                                 \
  (TC_PIV_ENABLE_DISCOVERY || TC_ENABLE_PIV_VCI || TC_ENABLE_PIV_CARD_CHECK)
#define TC_PIV_NEEDS_DISCOVERY_TWIC                                                                \
  (TC_PIV_ENABLE_TWIC_DISCOVERY || (TC_ENABLE_PIV_OBJECTS && TC_ENABLE_TWIC))
#define TC_PIV_NEEDS_DISCOVERY_READ (TC_PIV_NEEDS_DISCOVERY_PIV || TC_PIV_NEEDS_DISCOVERY_TWIC)
#if TC_PIV_EXPOSE_DISCOVERY && !TC_ENABLE_TLV
#error "Discovery Object parsing requires TLV"
#endif
#ifndef TC_PIV_ENABLE_CERTIFICATE_READ
#define TC_PIV_ENABLE_CERTIFICATE_READ TC_ENABLE_PIV_OBJECTS
#endif
#ifndef TC_PIV_ENABLE_CERTIFICATE_DECODE
#define TC_PIV_ENABLE_CERTIFICATE_DECODE TC_ENABLE_PIV_OBJECTS
#endif
#ifndef TC_PIV_ENABLE_CERTIFICATE_SLOT
#define TC_PIV_ENABLE_CERTIFICATE_SLOT TC_ENABLE_PIV_OBJECTS
#endif
#ifndef TC_PIV_ENABLE_CERTIFICATE_SM_SIGNER
#define TC_PIV_ENABLE_CERTIFICATE_SM_SIGNER TC_ENABLE_PIV_OBJECTS
#endif
#ifndef TC_PIV_ENABLE_CERTIFICATE_TWIC
#define TC_PIV_ENABLE_CERTIFICATE_TWIC TC_ENABLE_TWIC
#endif
#if (TC_PIV_ENABLE_CERTIFICATE_READ != 0 && TC_PIV_ENABLE_CERTIFICATE_READ != 1) ||                \
    (TC_PIV_ENABLE_CERTIFICATE_DECODE != 0 && TC_PIV_ENABLE_CERTIFICATE_DECODE != 1) ||            \
    (TC_PIV_ENABLE_CERTIFICATE_SLOT != 0 && TC_PIV_ENABLE_CERTIFICATE_SLOT != 1) ||                \
    (TC_PIV_ENABLE_CERTIFICATE_SM_SIGNER != 0 && TC_PIV_ENABLE_CERTIFICATE_SM_SIGNER != 1) ||      \
    (TC_PIV_ENABLE_CERTIFICATE_TWIC != 0 && TC_PIV_ENABLE_CERTIFICATE_TWIC != 1) ||                \
    (TC_PIV_ENABLE_CERTIFICATE_GZIP != 0 && TC_PIV_ENABLE_CERTIFICATE_GZIP != 1)
#error "PIV certificate container switches must be 0 or 1"
#endif
#define TC_PIV_EXPOSE_CERTIFICATE_DECODE (TC_PIV_ENABLE_CERTIFICATE_DECODE && TC_GZIP_NEEDS_DECODER)
#define TC_PIV_NEEDS_CERTIFICATE_DECODE                                                            \
  (TC_PIV_EXPOSE_CERTIFICATE_DECODE || TC_ENABLE_PIV_CARD_CHECK)
#define TC_PIV_NEEDS_CERTIFICATE_READ                                                              \
  (TC_PIV_ENABLE_CERTIFICATE_READ || TC_PIV_NEEDS_CERTIFICATE_DECODE)
#if (TC_PIV_ENABLE_CERTIFICATE_READ || TC_PIV_EXPOSE_CERTIFICATE_DECODE) && !TC_ENABLE_TLV
#error "PIV certificate containers require TLV"
#endif
#if (TC_PIV_ENABLE_CERTIFICATE_READ || TC_PIV_EXPOSE_CERTIFICATE_DECODE) &&                        \
    !(TC_PIV_ENABLE_CERTIFICATE_SLOT || TC_PIV_ENABLE_CERTIFICATE_SM_SIGNER ||                     \
      TC_PIV_ENABLE_CERTIFICATE_TWIC)
#error "PIV certificate containers require at least one profile"
#endif
#if TC_PIV_ENABLE_CERTIFICATE_GZIP && !TC_PIV_ENABLE_CERTIFICATE_DECODE
#error "Private certificate GZIP support requires certificate decoding"
#endif
#ifndef TC_PIV_ENABLE_PRINTED
#define TC_PIV_ENABLE_PRINTED TC_ENABLE_PIV_OBJECTS
#endif
#ifndef TC_PIV_ENABLE_TWIC_PRINTED
#define TC_PIV_ENABLE_TWIC_PRINTED TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#ifndef TC_PIV_ENABLE_FINGERPRINT
#define TC_PIV_ENABLE_FINGERPRINT TC_ENABLE_PIV_OBJECTS
#endif
#ifndef TC_PIV_ENABLE_FACE
#define TC_PIV_ENABLE_FACE TC_ENABLE_PIV_OBJECTS
#endif
#ifndef TC_PIV_ENABLE_TWIC_FACE
#define TC_PIV_ENABLE_TWIC_FACE TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#if (TC_PIV_ENABLE_PRINTED != 0 && TC_PIV_ENABLE_PRINTED != 1) ||                                  \
    (TC_PIV_ENABLE_TWIC_PRINTED != 0 && TC_PIV_ENABLE_TWIC_PRINTED != 1) ||                        \
    (TC_PIV_ENABLE_FINGERPRINT != 0 && TC_PIV_ENABLE_FINGERPRINT != 1) ||                          \
    (TC_PIV_ENABLE_FACE != 0 && TC_PIV_ENABLE_FACE != 1) ||                                        \
    (TC_PIV_ENABLE_TWIC_FACE != 0 && TC_PIV_ENABLE_TWIC_FACE != 1)
#error "PIV printed and biometric reader switches must be 0 or 1"
#endif
#define TC_PIV_EXPOSE_PRINTED (TC_PIV_ENABLE_PRINTED || TC_PIV_ENABLE_TWIC_PRINTED)
#define TC_PIV_NEEDS_PRINTED (TC_PIV_EXPOSE_PRINTED || TC_ENABLE_PIV_CARD_CHECK)
#define TC_PIV_NEEDS_TWIC_PRINTED                                                                  \
  (TC_PIV_NEEDS_PRINTED &&                                                                         \
   (TC_PIV_ENABLE_TWIC_PRINTED || (TC_ENABLE_TWIC && TC_ENABLE_PIV_OBJECTS)))
#define TC_PIV_NEEDS_FINGERPRINT (TC_PIV_ENABLE_FINGERPRINT || TC_ENABLE_CREDENTIAL)
#define TC_PIV_EXPOSE_FACE (TC_PIV_ENABLE_FACE || TC_PIV_ENABLE_TWIC_FACE)
#define TC_PIV_NEEDS_FACE (TC_PIV_EXPOSE_FACE || TC_ENABLE_CREDENTIAL)
#define TC_PIV_NEEDS_TWIC_FACE                                                                     \
  (TC_PIV_NEEDS_FACE && (TC_PIV_ENABLE_TWIC_FACE || (TC_ENABLE_TWIC && TC_ENABLE_PIV_OBJECTS)))
#if TC_PIV_EXPOSE_PRINTED && !TC_ENABLE_TLV
#error "Printed Information requires TLV"
#endif
#ifndef TC_PIV_ENABLE_SECURITY
#define TC_PIV_ENABLE_SECURITY TC_ENABLE_PIV_OBJECTS
#endif
#ifndef TC_PIV_ENABLE_CBEFF_READ
#define TC_PIV_ENABLE_CBEFF_READ TC_ENABLE_PIV_OBJECTS
#endif
#ifndef TC_PIV_ENABLE_CBEFF_METADATA
#define TC_PIV_ENABLE_CBEFF_METADATA TC_ENABLE_PIV_OBJECTS
#endif
#ifndef TC_PIV_ENABLE_CBEFF_FORMAT
#define TC_PIV_ENABLE_CBEFF_FORMAT TC_ENABLE_PIV_OBJECTS
#endif
#if (TC_PIV_ENABLE_SECURITY != 0 && TC_PIV_ENABLE_SECURITY != 1) ||                                \
    (TC_PIV_ENABLE_CBEFF_READ != 0 && TC_PIV_ENABLE_CBEFF_READ != 1) ||                            \
    (TC_PIV_ENABLE_CBEFF_METADATA != 0 && TC_PIV_ENABLE_CBEFF_METADATA != 1) ||                    \
    (TC_PIV_ENABLE_CBEFF_FORMAT != 0 && TC_PIV_ENABLE_CBEFF_FORMAT != 1)
#error "PIV Security Object and CBEFF switches must be 0 or 1"
#endif
#define TC_PIV_NEEDS_SECURITY                                                                      \
  (TC_PIV_ENABLE_SECURITY || TC_ENABLE_CREDENTIAL || TC_ENABLE_PIV_CARD_CHECK)
#define TC_PIV_NEEDS_CBEFF_READ (TC_PIV_ENABLE_CBEFF_READ || TC_PIV_NEEDS_CBEFF_METADATA)
#define TC_PIV_NEEDS_CBEFF_METADATA (TC_PIV_ENABLE_CBEFF_METADATA || TC_ENABLE_CREDENTIAL)
#define TC_PIV_NEEDS_CBEFF_FORMAT (TC_PIV_ENABLE_CBEFF_FORMAT || TC_ENABLE_CREDENTIAL)
#if TC_PIV_ENABLE_SECURITY && !TC_ENABLE_TLV
#error "PIV Security Object parsing requires TLV"
#endif
#ifndef TC_ENABLE_CREDENTIAL
#define TC_ENABLE_CREDENTIAL TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_ENABLE_PIV_CVC_SIGNER_AUTHENTICATION
#define TC_ENABLE_PIV_CVC_SIGNER_AUTHENTICATION TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#ifndef TC_ENABLE_TWIC_CVC_SIGNER_AUTHENTICATION
#define TC_ENABLE_TWIC_CVC_SIGNER_AUTHENTICATION TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#if (TC_ENABLE_PIV_CVC_SIGNER_AUTHENTICATION != 0 &&                                               \
     TC_ENABLE_PIV_CVC_SIGNER_AUTHENTICATION != 1) ||                                              \
    (TC_ENABLE_TWIC_CVC_SIGNER_AUTHENTICATION != 0 &&                                              \
     TC_ENABLE_TWIC_CVC_SIGNER_AUTHENTICATION != 1)
#error "CVC signer authentication switches must be 0 or 1"
#endif
#if TC_ENABLE_PIV_CVC_SIGNER_AUTHENTICATION &&                                                     \
    (!TC_PIV_CVC_NEEDS_VERIFY || !TC_ENABLE_X509_REVOCATION_COVERAGE)
#error "CVC signer authentication requires CVC verification and X.509 trust support"
#endif
#if TC_ENABLE_TWIC_CVC_SIGNER_AUTHENTICATION && !TC_ENABLE_PIV_CVC_SIGNER_AUTHENTICATION
#error "TWIC signer authentication requires CVC signer authentication"
#endif
#define TC_PIV_HAS_TWIC_SIGNER_OIDS                                                                \
  (TC_ENABLE_TWIC || TC_ENABLE_TWIC_CERTIFICATE_IDENTITY ||                                        \
   TC_ENABLE_TWIC_CVC_SIGNER_AUTHENTICATION)
#ifndef TC_ENABLE_PIV_CHUID_AUTHENTICATION
#define TC_ENABLE_PIV_CHUID_AUTHENTICATION TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#if TC_ENABLE_PIV_CHUID_AUTHENTICATION != 0 && TC_ENABLE_PIV_CHUID_AUTHENTICATION != 1
#error "TC_ENABLE_PIV_CHUID_AUTHENTICATION must be 0 or 1"
#endif
#if TC_ENABLE_PIV_CHUID_AUTHENTICATION &&                                                          \
    (!TC_ENABLE_PIV_CHUID || !TC_PIV_ENABLE_CMS_CHUID || !TC_ENABLE_PIV_CERTIFICATE_IDENTITY ||    \
     !TC_ENABLE_CMS_SIGNED_DATA_PATH || !TC_ENABLE_X509_REVOCATION_COVERAGE)
#error "CHUID authentication requires a CHUID reader, card profile and CMS trust support"
#endif
#if TC_ENABLE_PIV_CHUID_AUTHENTICATION &&                                                          \
    !(TC_PIV_CHUID_ENABLE_PIV || TC_PIV_CHUID_ENABLE_PIV_LEGACY ||                                 \
      (TC_PIV_CHUID_ENABLE_TWIC_SIGNED && TC_PIV_NEEDS_TWIC_IDENTIFIERS &&                         \
       TC_PIV_CMS_NEEDS_TWIC_OIDS))
#error "CHUID authentication requires a viable signed PIV or TWIC route"
#endif
#ifndef TC_PIV_ENABLE_BIOMETRIC_EMBEDDED_SIGNER
#define TC_PIV_ENABLE_BIOMETRIC_EMBEDDED_SIGNER TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#if TC_PIV_ENABLE_BIOMETRIC_EMBEDDED_SIGNER != 0 && TC_PIV_ENABLE_BIOMETRIC_EMBEDDED_SIGNER != 1
#error "TC_PIV_ENABLE_BIOMETRIC_EMBEDDED_SIGNER must be 0 or 1"
#endif
#if TC_PIV_ENABLE_BIOMETRIC_EMBEDDED_SIGNER &&                                                     \
    (!TC_ENABLE_PIV_CHUID_AUTHENTICATION || !TC_PIV_ENABLE_CMS_BIOMETRIC)
#error "Embedded biometric signer verification requires CHUID authentication and biometric CMS"
#endif
#if (TC_ENABLE_PIV_OIDS != 0 && TC_ENABLE_PIV_OIDS != 1) ||                                        \
    (TC_ENABLE_X509_PATH != 0 && TC_ENABLE_X509_PATH != 1) ||                                      \
    (TC_ENABLE_X509_REVOCATION != 0 && TC_ENABLE_X509_REVOCATION != 1) ||                          \
    (TC_ENABLE_X509_OCSP != 0 && TC_ENABLE_X509_OCSP != 1) ||                                      \
    (TC_ENABLE_CMS != 0 && TC_ENABLE_CMS != 1) ||                                                  \
    (TC_ENABLE_CMS_VALIDATION != 0 && TC_ENABLE_CMS_VALIDATION != 1) ||                            \
    (TC_ENABLE_LDS != 0 && TC_ENABLE_LDS != 1) ||                                                  \
    (TC_ENABLE_PIV_OBJECTS != 0 && TC_ENABLE_PIV_OBJECTS != 1) ||                                  \
    (TC_ENABLE_CREDENTIAL != 0 && TC_ENABLE_CREDENTIAL != 1)
#error "Certificate layer switches must be 0 or 1"
#endif
#if TC_ENABLE_X509_PATH && !TC_ENABLE_X509
#error "X.509 path validation requires the X.509 reader"
#endif
#if TC_ENABLE_X509_REVOCATION && !TC_ENABLE_X509_PATH
#error "X.509 revocation requires path validation"
#endif
#if TC_ENABLE_X509_OCSP && !TC_ENABLE_X509_PATH
#error "X.509 OCSP requires path validation"
#endif
/* A byKey ResponderID is a SHA-1 key hash (RFC 6960 4.2.1). */
#if TC_X509_NEEDS_OCSP_VERIFY && !TC_ENABLE_SHA1
#error "X.509 OCSP response verification requires SHA-1"
#endif
#if TC_ENABLE_X509_OCSP_REQUEST_FROM_CERTIFICATE && !TC_ENABLE_SHA1 && !TC_ENABLE_SHA256
#error "OCSP request encoding from certificates requires SHA-1 or SHA-256"
#endif
#if TC_ENABLE_CMS && (!TC_ENABLE_X509 || !TC_TLV_ENABLE_BER || !TC_ENABLE_PIV_OIDS)
#error "CMS requires X.509, BER parsing, and PIV/TWIC identifier classification"
#endif
#if TC_ENABLE_CMS_VALIDATION && (!TC_ENABLE_CMS || !TC_ENABLE_X509_REVOCATION)
#error "CMS validation requires CMS and X.509 revocation support"
#endif
#define TC_LDS_OP_READ 1u
#define TC_LDS_OP_CONTENT 2u
#define TC_LDS_OP_HASH_FIND 4u
#define TC_LDS_OP_ALL (TC_LDS_OP_READ | TC_LDS_OP_CONTENT | TC_LDS_OP_HASH_FIND)
#ifndef TC_LDS_OPERATIONS
#define TC_LDS_OPERATIONS TC_LDS_OP_ALL
#endif
#ifndef TC_ENABLE_PIV_SECURITY_AUTHENTICATION
#define TC_ENABLE_PIV_SECURITY_AUTHENTICATION TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#if TC_ENABLE_PIV_SECURITY_AUTHENTICATION != 0 && TC_ENABLE_PIV_SECURITY_AUTHENTICATION != 1
#error "Security Object authentication switch must be 0 or 1"
#endif
#if TC_ENABLE_PIV_SECURITY_AUTHENTICATION && (!TC_ENABLE_DER || !TC_ENABLE_TLV)
#error "Security Object authentication requires DER and TLV"
#endif
#ifndef TC_PIV_SECURITY_DIGEST_HASH_ALGORITHMS
#define TC_PIV_SECURITY_DIGEST_HASH_ALGORITHMS 0u
#endif
#define TC_LDS_HASH_ALL_ENABLED 32u
#ifndef TC_LDS_HASH_CHECK_ALGORITHMS
#define TC_LDS_HASH_CHECK_ALGORITHMS TC_LDS_HASH_ALL_ENABLED
#endif
#if (TC_LDS_OPERATIONS & ~TC_LDS_OP_ALL) ||                                                        \
    (TC_LDS_OPERATIONS != 0 && TC_LDS_OPERATIONS != TC_LDS_OP_ALL &&                               \
     !(TC_ENABLE_LDS || TC_ENABLE_PIV_OBJECTS))
#error "Invalid LDS operation selection or LDS support is disabled"
#endif
#define TC_LDS_HASH_PROVIDERS                                                                      \
  (TC_ENABLE_SHA1 | (TC_ENABLE_SHA224 << 1) | (TC_ENABLE_SHA256 << 2) | (TC_ENABLE_SHA384 << 3) |  \
   (TC_ENABLE_SHA512 << 4))
#if TC_LDS_HASH_CHECK_ALGORITHMS != 0 &&                                                           \
    TC_LDS_HASH_CHECK_ALGORITHMS != TC_LDS_HASH_ALL_ENABLED &&                                     \
    ((TC_LDS_HASH_CHECK_ALGORITHMS & TC_LDS_HASH_PROVIDERS) != TC_LDS_HASH_CHECK_ALGORITHMS ||     \
     !(TC_ENABLE_LDS || TC_ENABLE_PIV_OBJECTS))
#error "LDS hash checks require LDS support and the selected digest algorithms"
#endif
#if TC_PIV_SECURITY_DIGEST_HASH_ALGORITHMS && !TC_ENABLE_PIV_SECURITY_AUTHENTICATION
#error "Mapped Security Object digests require Security Object authentication"
#endif
#if TC_PIV_SECURITY_DIGEST_HASH_ALGORITHMS != TC_LDS_HASH_ALL_ENABLED &&                           \
    (TC_PIV_SECURITY_DIGEST_HASH_ALGORITHMS & TC_LDS_HASH_PROVIDERS) !=                            \
        TC_PIV_SECURITY_DIGEST_HASH_ALGORITHMS
#error "Mapped Security Object digests require the selected hash providers"
#endif
#undef TC_LDS_HASH_PROVIDERS
#if TC_ENABLE_LDS && !TC_ENABLE_DER
#error "LDS security objects require DER parsing"
#endif
#if (TC_ENABLE_LDS || TC_ENABLE_PIV_OBJECTS) && (TC_LDS_OPERATIONS & TC_LDS_OP_CONTENT) &&         \
    !TC_TLV_ENABLE_BER
#error "LDS OCTET STRING content parsing requires BER"
#endif
#if TC_ENABLE_PIV_OBJECTS && (!TC_ENABLE_CMS || !TC_ENABLE_FASCN || !TC_ENABLE_PIV_OIDS)
#error "PIV object readers require CMS, FASC-N, and PIV identifiers"
#endif
#if TC_ENABLE_TWIC && TC_ENABLE_PIV_OBJECTS && !TC_ENABLE_TWIC_UUID
#error "TWIC card objects require the TWIC UUID helpers"
#endif
#if TC_ENABLE_CREDENTIAL &&                                                                        \
    (!TC_ENABLE_PIV_OBJECTS || !TC_ENABLE_PIV_CHUID || !TC_ENABLE_CMS_VALIDATION)
#error "Credential composition requires PIV objects, CHUID, and CMS validation"
#endif

#endif
