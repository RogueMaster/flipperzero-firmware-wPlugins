/*
 * SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
/* Umbrella header for the configured build. It includes the header of every
 * enabled module.
 * Contracts: docs/api.md. */
#ifndef TINY_CRYPTO_H_
#define TINY_CRYPTO_H_

/* Include this umbrella for the configured product profile. Granular headers
 * remain available when firmware wants to minimize preprocessing work. */
#include <tiny_crypto/common.h>
#if TC_ENABLE_GZIP
#include <tiny_crypto/gzip.h>
#endif
#if TC_ENABLE_CRC
#include <tiny_crypto/crc.h>
#endif
#if TC_ENABLE_EC
#include <tiny_crypto/ec.h>
#endif
#if TC_ENABLE_RSA
#include <tiny_crypto/rsa.h>
#endif
#if TC_PIV_SM_CORE
#include <tiny_crypto/piv_sm.h>
#if TC_PIV_SM_NEEDS_AUTHENTICATE
#include <tiny_crypto/piv_sm_authenticate.h>
#endif
#endif

#if TC_ENABLE_TLV
#include <tiny_crypto/tlv.h>
#endif
#if TC_ENABLE_APDU
#include <tiny_crypto/apdu.h>
#endif
#if TC_ENABLE_SCP
#include <tiny_crypto/scp.h>
#endif
#if TC_ENABLE_OSDP_SC
#include <tiny_crypto/osdp_sc.h>
#endif
#if TC_ENABLE_PIV_COMMAND
#include <tiny_crypto/piv_command.h>
#endif
#if TC_ENABLE_PIV_SM_APDU
#include <tiny_crypto/piv_sm_apdu.h>
#endif
#if TC_ENABLE_PIV_VCI
#include <tiny_crypto/piv_vci.h>
#endif
#if TC_PIV_HAS_CATALOG
#include <tiny_crypto/piv_catalog.h>
#endif
#if TC_PIV_NEEDS_KEY_PROOF
#include <tiny_crypto/piv_key_proof.h>
#endif
#if TC_PIV_NEEDS_CARD_REPORT || TC_PIV_NEEDS_CARD_CRL_TARGETS ||                                   \
    TC_PIV_NEEDS_CARD_CERTIFICATE_VALIDATION
#include <tiny_crypto/piv_card_check.h>
#endif
#if TC_ENABLE_AAMVA
#include <tiny_crypto/aamva.h>
#endif
#if TC_ENABLE_TWIC_TPK || TC_ENABLE_TWIC_OBJECT_CRYPTO
#include <tiny_crypto/twic_tpk.h>
#endif
#if TC_ENABLE_DER
#include <tiny_crypto/der.h>
#include <tiny_crypto/key.h>
#endif
#if TC_EAC_CVC_NEEDS_PARSING || TC_ENABLE_EAC_CVC_CHECK_ENCODING
#include <tiny_crypto/eac_cvc.h>
#endif
#if TC_X509_NEEDS_CERTIFICATE || TC_ENABLE_X509_TIME || TC_ENABLE_X509_PUBLIC_KEY ||               \
    TC_ENABLE_X509_EXTENSIONS || TC_ENABLE_X509_NATIVE_PROVIDER || TC_ENABLE_X509_SIGNATURE ||     \
    TC_ENABLE_X509_NAMES
#include <tiny_crypto/x509.h>
#endif
#if TC_ENABLE_X509_NATIVE_PROVIDER
#include <tiny_crypto/x509_crypto.h>
#endif
#if TC_ENABLE_KEY_CHALLENGE
#include <tiny_crypto/key_challenge.h>
#endif
#if TC_X509_NEEDS_PATH_WORKSPACE
#include <tiny_crypto/x509_path.h>
#endif
#if TC_X509_NEEDS_PATH || TC_X509_NEEDS_STORE_SNAPSHOT
#include <tiny_crypto/x509_store.h>
#endif
#if TC_ENABLE_TRUST_ANCHOR_FORMAT
#include <tiny_crypto/x509_trust_anchor.h>
#endif
#if TC_ENABLE_X509_ANCHOR_CONVERSION
#include <tiny_crypto/x509_store.h>
#endif
#if TC_X509_NEEDS_CRL_READ || TC_X509_NEEDS_CRL_EXTENSIONS
#include <tiny_crypto/x509_crl.h>
#endif
#if TC_X509_NEEDS_CRL_PREPARE
#include <tiny_crypto/x509_crl_source.h>
#endif
#if TC_X509_NEEDS_CRL_RESOLVE
#include <tiny_crypto/x509_revocation.h>
#endif
#if TC_X509_NEEDS_OCSP_PARSE || TC_ENABLE_X509_OCSP_REQUEST || TC_X509_NEEDS_OCSP_REQUEST_ENCODE
#include <tiny_crypto/x509_ocsp.h>
#endif
#if TC_ENABLE_PIV_OIDS
#include <tiny_crypto/piv_oid.h>
#endif
#if TC_CMS_NEEDS_READERS
#include <tiny_crypto/cms.h>
#endif
#if TC_CMS_NEEDS_SIGNER_PATH
#include <tiny_crypto/cms_validation.h>
#endif
#if TC_VALIDATION_NEEDS_WORKSPACE
#include <tiny_crypto/validation.h>
#endif
#if TC_ENABLE_FASCN
#include <tiny_crypto/fascn.h>
#endif
#if TC_ENABLE_TWIC_UUID
#include <tiny_crypto/twic_uuid.h>
#endif
#if TC_ENABLE_LDS || TC_ENABLE_PIV_OBJECTS || TC_ENABLE_PIV_SECURITY_AUTHENTICATION
#include <tiny_crypto/lds.h>
#endif
#if TC_PIV_NEEDS_CARD_IDENTIFIERS
#include <tiny_crypto/piv_card.h>
#endif
#if TC_PIV_NEEDS_CMS
#include <tiny_crypto/piv_cms.h>
#endif
#if TC_PIV_ENABLE_SECURITY || TC_ENABLE_PIV_OBJECTS
#include <tiny_crypto/piv_security.h>
#endif
#if TC_PIV_ENABLE_CBEFF_READ || TC_PIV_ENABLE_CBEFF_METADATA || TC_PIV_ENABLE_CBEFF_FORMAT
#include <tiny_crypto/piv_cbeff.h>
#endif
#if TC_PIV_ENABLE_FINGERPRINT || TC_PIV_EXPOSE_FACE
#include <tiny_crypto/piv_biometric.h>
#endif
#if TC_PIV_EXPOSE_PRINTED || TC_ENABLE_PIV_OBJECTS
#include <tiny_crypto/piv_printed.h>
#endif
#if TC_PIV_ENABLE_CERTIFICATE_READ || TC_PIV_EXPOSE_CERTIFICATE_DECODE
#include <tiny_crypto/piv_certificate.h>
#endif
#if TC_PIV_EXPOSE_DISCOVERY || TC_PIV_ENABLE_DISCOVERY_PIN_REFERENCE
#include <tiny_crypto/piv_discovery.h>
#endif
#if TC_PIV_NEEDS_OBJECT_CONTAINER || TC_PIV_ENABLE_BIT_GROUP
#include <tiny_crypto/piv_card_objects.h>
#endif
#if TC_PIV_CVC_NEEDS_READ
#include <tiny_crypto/piv_cvc.h>
#endif
#if TC_ENABLE_PIV_CHUID
#include <tiny_crypto/piv_chuid.h>
#endif
#if TC_ENABLE_CREDENTIAL
#include <tiny_crypto/credential.h>
#endif
#if TC_ENABLE_TWIC_CCL
#include <tiny_crypto/twic_ccl.h>
#endif
#if TC_ENABLE_MD5
#include <tiny_crypto/md5.h>
#endif

#if TC_ENABLE_KMAC256
#include <tiny_crypto/kmac.h>
#endif

#if TC_ENABLE_AES
#include <tiny_crypto/aes.h>
#if TC_AES_ENABLE_DYNAMIC
#include <tiny_crypto/aes_dynamic.h>
#endif
#if TC_AES_ENABLE_KW
#include <tiny_crypto/aes_kw.h>
#endif
#endif

#if TC_ENABLE_DES
#include <tiny_crypto/des.h>
#endif

#include <tiny_crypto/hash.h>

#if TC_ENABLE_KDF || TC_KBKDF_FIXED_INPUT_PUBLIC
#include <tiny_crypto/kdf.h>
#endif
#if TC_ENABLE_AN10922
#include <tiny_crypto/an10922.h>
#endif
#if TC_ENABLE_CHACHA20 || TC_ENABLE_SALSA20
#include <tiny_crypto/stream.h>
#endif
#if TC_ENABLE_BLAKE2
#include <tiny_crypto/blake2.h>
#endif
#if TC_ENABLE_PBKDF2
#include <tiny_crypto/pbkdf2.h>
#endif
#if TC_ENABLE_HKDF
#include <tiny_crypto/hkdf.h>
#endif
#if TC_ENABLE_SSKDF
#include <tiny_crypto/sskdf.h>
#endif
#if TC_ENABLE_DRBG
#include <tiny_crypto/drbg.h>
#endif

#endif
