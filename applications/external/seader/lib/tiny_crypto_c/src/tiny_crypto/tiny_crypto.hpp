/*
 * SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
/* Umbrella header for the enabled C++ wrappers.
 * Contracts, statuses and lifetimes follow the C header. Conventions:
 * docs/cpp.md. Library-wide contracts: docs/api.md. */
#ifndef TINY_CRYPTO_HPP_
#define TINY_CRYPTO_HPP_

#ifndef __cplusplus
#error Do not include tiny_crypto.hpp in a C project, include tiny_crypto.h instead
#endif

#include <tiny_crypto/tiny_crypto.h>
#include <tiny_crypto/common.hpp>
#if TC_ENABLE_CRC
#include <tiny_crypto/crc.hpp>
#endif
#if TC_ENABLE_AN10922
#include <tiny_crypto/an10922.hpp>
#endif
#if TC_ENABLE_AAMVA
#include <tiny_crypto/aamva.hpp>
#endif
#if TC_ENABLE_FASCN
#include <tiny_crypto/fascn.hpp>
#endif
#if TC_ENABLE_SCP
#include <tiny_crypto/scp.hpp>
#if TC_SCP_ENABLE_01 || TC_SCP_ENABLE_02
#include <tiny_crypto/scp_tdea.hpp>
#endif
#if TC_SCP_ENABLE_03
#include <tiny_crypto/scp03.hpp>
#endif
#if TC_SCP_ENABLE_11
#include <tiny_crypto/scp11.hpp>
#include <tiny_crypto/scp11_certificates.hpp>
#endif
#endif
#if TC_ENABLE_OSDP_SC
#include <tiny_crypto/osdp_sc.hpp>
#endif
#if TC_ENABLE_GZIP
#include <tiny_crypto/gzip.hpp>
#endif
#if TC_ENABLE_RSA
#include <tiny_crypto/rsa.hpp>
#endif
#if TC_PIV_SM_CORE
#include <tiny_crypto/piv_sm.hpp>
#endif
#if TC_ENABLE_EC
#include <tiny_crypto/ec.hpp>
#endif

#if TC_ENABLE_TLV
#include <tiny_crypto/tlv.hpp>
#endif
#if TC_ENABLE_DER
#include <tiny_crypto/der.hpp>
#endif
#if TC_X509_EXPOSE_CERTIFICATE_READ || TC_ENABLE_X509_TIME || TC_ENABLE_X509_PUBLIC_KEY ||         \
    TC_ENABLE_X509_EXTENSIONS || TC_ENABLE_X509_NAMES || TC_ENABLE_X509
#include <tiny_crypto/x509.hpp>
#endif
#if TC_ENABLE_X509_CRL_READ || TC_ENABLE_X509_CRL_EXTENSIONS || TC_X509_NEEDS_CRL_INDEX
#include <tiny_crypto/x509_crl.hpp>
#endif
#if TC_ENABLE_X509 || TC_ENABLE_X509_NAMES || TC_ENABLE_X509_SIGNATURE ||                          \
    TC_ENABLE_X509_NATIVE_PROVIDER || TC_ENABLE_X509_ANCHOR_CONVERSION ||                          \
    TC_ENABLE_TRUST_ANCHOR_FORMAT || TC_X509_EXPOSE_ARRAY_SOURCE ||                                \
    TC_X509_NEEDS_PATH_WORKSPACE || TC_X509_NEEDS_CRL_PREPARE || TC_X509_NEEDS_CRL_RESOLVE ||      \
    TC_ENABLE_X509_OCSP_READ || TC_ENABLE_X509_OCSP_REQUEST
#include <tiny_crypto/x509_validation.hpp>
#endif
#if TC_EAC_CVC_NEEDS_PARSING || TC_ENABLE_EAC_CVC_CHECK_ENCODING
#include <tiny_crypto/eac_cvc.hpp>
#endif
#if TC_ENABLE_LDS || TC_ENABLE_PIV_OBJECTS
#include <tiny_crypto/lds.hpp>
#endif
#if TC_ENABLE_KEY_CHALLENGE
#include <tiny_crypto/key_challenge.hpp>
#endif
#if TC_CMS_NEEDS_READERS || TC_VALIDATION_NEEDS_WORKSPACE || TC_ENABLE_CREDENTIAL
#include <tiny_crypto/cms.hpp>
#endif
#if TC_ENABLE_APDU
#include <tiny_crypto/apdu.hpp>
#endif
#if TC_ENABLE_PIV_COMMAND
#include <tiny_crypto/piv_command.hpp>
#endif
#if TC_ENABLE_PIV_SM_APDU
#include <tiny_crypto/piv_sm_apdu.hpp>
#endif
#if TC_ENABLE_PIV_VCI
#include <tiny_crypto/piv_vci.hpp>
#endif
#if TC_PIV_HAS_CATALOG
#include <tiny_crypto/piv_catalog.hpp>
#endif
#if TC_PIV_NEEDS_KEY_PROOF
#include <tiny_crypto/piv_key_proof.hpp>
#endif
#if TC_ENABLE_PIV_OIDS || TC_PIV_NEEDS_CARD_IDENTIFIERS
#include <tiny_crypto/piv_card.hpp>
#endif
#if TC_PIV_SM_CORE || TC_ENABLE_PIV_SM_APDU || TC_ENABLE_PIV_CHUID || TC_PIV_CVC_NEEDS_READ ||     \
    TC_ENABLE_CREDENTIAL || TC_ENABLE_PIV_OBJECTS || TC_PIV_NEEDS_CMS || TC_PIV_ENABLE_SECURITY || \
    TC_PIV_ENABLE_CBEFF_READ || TC_PIV_ENABLE_CBEFF_METADATA || TC_PIV_ENABLE_CBEFF_FORMAT ||      \
    TC_PIV_ENABLE_FINGERPRINT || TC_PIV_EXPOSE_FACE || TC_PIV_EXPOSE_PRINTED ||                    \
    TC_PIV_ENABLE_CERTIFICATE_READ || TC_PIV_EXPOSE_CERTIFICATE_DECODE ||                          \
    TC_PIV_EXPOSE_DISCOVERY || TC_PIV_ENABLE_DISCOVERY_PIN_REFERENCE ||                            \
    TC_PIV_NEEDS_OBJECT_CONTAINER || TC_PIV_ENABLE_BIT_GROUP
#include <tiny_crypto/piv_objects.hpp>
#endif
#if TC_PIV_NEEDS_CARD_REPORT || TC_PIV_NEEDS_CARD_CRL_TARGETS ||                                   \
    TC_PIV_NEEDS_CARD_CERTIFICATE_VALIDATION
#include <tiny_crypto/piv_card_check.hpp>
#endif
#if TC_ENABLE_TWIC_UUID || TC_ENABLE_TWIC_TPK || TC_ENABLE_TWIC_OBJECT_CRYPTO
#include <tiny_crypto/twic.hpp>
#endif
#if TC_ENABLE_TWIC_CCL
#include <tiny_crypto/twic_ccl.hpp>
#endif

#if TC_ENABLE_KMAC256
#include <tiny_crypto/kmac.hpp>
#endif

#if TC_ENABLE_AES
#include <tiny_crypto/aes.hpp>
#if TC_AES_ENABLE_DYNAMIC
#include <tiny_crypto/aes_dynamic.hpp>
#endif
#if TC_AES_ENABLE_KW
#include <tiny_crypto/aes_kw.hpp>
#endif
#endif

#if TC_ENABLE_DES
#include <tiny_crypto/des.hpp>
#endif

#if TC_ENABLE_MD5 || TC_ENABLE_SHA1 || TC_ENABLE_SHA224 || TC_ENABLE_SHA256 || TC_ENABLE_SHA384 || \
    TC_ENABLE_SHA512
#include <tiny_crypto/hash.hpp>
#endif

#if TC_ENABLE_KDF || TC_KBKDF_FIXED_INPUT_PUBLIC
#include <tiny_crypto/kdf.hpp>
#endif
#if TC_ENABLE_CHACHA20 || TC_ENABLE_SALSA20
#include <tiny_crypto/stream.hpp>
#endif
#if TC_ENABLE_BLAKE2
#include <tiny_crypto/blake2.hpp>
#endif
#if TC_ENABLE_PBKDF2
#include <tiny_crypto/pbkdf2.hpp>
#endif
#if TC_ENABLE_HKDF
#include <tiny_crypto/hkdf.hpp>
#endif

#if TC_ENABLE_SSKDF
#include <tiny_crypto/sskdf.hpp>
#endif

#if TC_ENABLE_DRBG
#include <tiny_crypto/drbg.hpp>
#endif

#endif
