/*
 * SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
/* CMAC consumers and key derivation dependencies.
 * Configuration: docs/configuration.md. Contracts: docs/api.md. */
#ifndef TINY_CRYPTO_CONFIG_RESOLVING
#include "config.h"
#else

/* AN10922 calls the shared block and CMAC primitives. Defaults follow the
 * public CMAC options as a convenience for existing C profiles. */
#ifndef TC_ENABLE_AN10922
#define TC_ENABLE_AN10922 TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_AN10922_ENABLE_AES128
#define TC_AN10922_ENABLE_AES128 TC_AES_ENABLE_CMAC
#endif
#ifndef TC_AN10922_ENABLE_TDEA2
#define TC_AN10922_ENABLE_TDEA2 TC_DES_ENABLE_CMAC
#endif
#ifndef TC_AN10922_ENABLE_TDEA3
#define TC_AN10922_ENABLE_TDEA3 TC_DES_ENABLE_CMAC
#endif
#define TC_AN10922_HAVE_AES (TC_ENABLE_AN10922 && TC_ENABLE_AES && TC_AN10922_ENABLE_AES128)
#define TC_AN10922_HAVE_TDEA2                                                                      \
  (TC_ENABLE_AN10922 && TC_ENABLE_DES && TC_DES_ENABLE_TDES && TC_AN10922_ENABLE_TDEA2)
#define TC_AN10922_HAVE_TDEA3                                                                      \
  (TC_ENABLE_AN10922 && TC_ENABLE_DES && TC_DES_ENABLE_TDES && TC_AN10922_ENABLE_TDEA3)
#define TC_AN10922_HAVE_TDEA (TC_AN10922_HAVE_TDEA2 || TC_AN10922_HAVE_TDEA3)
#if TC_ENABLE_AN10922 != 0 && TC_ENABLE_AN10922 != 1
#error "TC_ENABLE_AN10922 must be 0 or 1"
#endif
#if TC_ENABLE_AN10922 && !(TC_AN10922_HAVE_AES || TC_AN10922_HAVE_TDEA)
#error "AN10922 requires an enabled AES-128 or TDEA diversification algorithm"
#endif
#ifndef TC_DES_BINDING_BLOCK_ENCRYPT_WIDTHS
#define TC_DES_BINDING_BLOCK_ENCRYPT_WIDTHS 0
#endif
#ifndef TC_DES_BINDING_BLOCK_DECRYPT_WIDTHS
#define TC_DES_BINDING_BLOCK_DECRYPT_WIDTHS 0
#endif
#ifndef TC_DES_BINDING_CBC_ENCRYPT_WIDTHS
#define TC_DES_BINDING_CBC_ENCRYPT_WIDTHS 0
#endif
#ifndef TC_DES_BINDING_CBC_DECRYPT_WIDTHS
#define TC_DES_BINDING_CBC_DECRYPT_WIDTHS 0
#endif
#ifndef TC_DES_BINDING_CBC_ENCRYPT_INVERSE_WIDTHS
#define TC_DES_BINDING_CBC_ENCRYPT_INVERSE_WIDTHS 0
#endif
#ifndef TC_DES_BINDING_CBC_DECRYPT_INVERSE_WIDTHS
#define TC_DES_BINDING_CBC_DECRYPT_INVERSE_WIDTHS 0
#endif
#ifndef TC_DES_BINDING_CTR_WIDTHS
#define TC_DES_BINDING_CTR_WIDTHS 0
#endif
#ifndef TC_DES_BINDING_OFB_WIDTHS
#define TC_DES_BINDING_OFB_WIDTHS 0
#endif
#ifndef TC_DES_BINDING_CFB1_ENCRYPT_WIDTHS
#define TC_DES_BINDING_CFB1_ENCRYPT_WIDTHS 0
#endif
#ifndef TC_DES_BINDING_CFB1_DECRYPT_WIDTHS
#define TC_DES_BINDING_CFB1_DECRYPT_WIDTHS 0
#endif
#ifndef TC_DES_BINDING_CFB8_ENCRYPT_WIDTHS
#define TC_DES_BINDING_CFB8_ENCRYPT_WIDTHS 0
#endif
#ifndef TC_DES_BINDING_CFB8_DECRYPT_WIDTHS
#define TC_DES_BINDING_CFB8_DECRYPT_WIDTHS 0
#endif
#ifndef TC_DES_BINDING_CFB64_ENCRYPT_WIDTHS
#define TC_DES_BINDING_CFB64_ENCRYPT_WIDTHS 0
#endif
#ifndef TC_DES_BINDING_CFB64_DECRYPT_WIDTHS
#define TC_DES_BINDING_CFB64_DECRYPT_WIDTHS 0
#endif
#if TC_DES_BINDING_BLOCK_ENCRYPT_WIDTHS < 0 || TC_DES_BINDING_BLOCK_ENCRYPT_WIDTHS > 7 ||          \
    TC_DES_BINDING_BLOCK_DECRYPT_WIDTHS < 0 || TC_DES_BINDING_BLOCK_DECRYPT_WIDTHS > 7 ||          \
    TC_DES_BINDING_CBC_ENCRYPT_WIDTHS < 0 || TC_DES_BINDING_CBC_ENCRYPT_WIDTHS > 7 ||              \
    TC_DES_BINDING_CBC_DECRYPT_WIDTHS < 0 || TC_DES_BINDING_CBC_DECRYPT_WIDTHS > 7 ||              \
    TC_DES_BINDING_CBC_ENCRYPT_INVERSE_WIDTHS < 0 ||                                               \
    TC_DES_BINDING_CBC_ENCRYPT_INVERSE_WIDTHS > 7 ||                                               \
    TC_DES_BINDING_CBC_DECRYPT_INVERSE_WIDTHS < 0 ||                                               \
    TC_DES_BINDING_CBC_DECRYPT_INVERSE_WIDTHS > 7 || TC_DES_BINDING_CTR_WIDTHS < 0 ||              \
    TC_DES_BINDING_CTR_WIDTHS > 7 || TC_DES_BINDING_OFB_WIDTHS < 0 ||                              \
    TC_DES_BINDING_OFB_WIDTHS > 7 || TC_DES_BINDING_CFB1_ENCRYPT_WIDTHS < 0 ||                     \
    TC_DES_BINDING_CFB1_ENCRYPT_WIDTHS > 7 || TC_DES_BINDING_CFB1_DECRYPT_WIDTHS < 0 ||            \
    TC_DES_BINDING_CFB1_DECRYPT_WIDTHS > 7 || TC_DES_BINDING_CFB8_ENCRYPT_WIDTHS < 0 ||            \
    TC_DES_BINDING_CFB8_ENCRYPT_WIDTHS > 7 || TC_DES_BINDING_CFB8_DECRYPT_WIDTHS < 0 ||            \
    TC_DES_BINDING_CFB8_DECRYPT_WIDTHS > 7 || TC_DES_BINDING_CFB64_ENCRYPT_WIDTHS < 0 ||           \
    TC_DES_BINDING_CFB64_ENCRYPT_WIDTHS > 7 || TC_DES_BINDING_CFB64_DECRYPT_WIDTHS < 0 ||          \
    TC_DES_BINDING_CFB64_DECRYPT_WIDTHS > 7
#error "Invalid DES binding key width mask"
#endif
#define TC_DES_BINDING_MASK(mode) (TC_ENABLE_DES ? TC_DES_BINDING_##mode##_WIDTHS : 0)
#define TC_DES_BINDING_BLOCK_MASK                                                                  \
  (TC_DES_BINDING_MASK(BLOCK_ENCRYPT) | TC_DES_BINDING_MASK(BLOCK_DECRYPT))
#define TC_DES_BINDING_CBC_ENCRYPT_MASK                                                            \
  (TC_DES_BINDING_MASK(CBC_ENCRYPT) | TC_DES_BINDING_MASK(CBC_ENCRYPT_INVERSE))
#define TC_DES_BINDING_CBC_DECRYPT_MASK                                                            \
  (TC_DES_BINDING_MASK(CBC_DECRYPT) | TC_DES_BINDING_MASK(CBC_DECRYPT_INVERSE))
#define TC_DES_BINDING_CBC_MASK (TC_DES_BINDING_CBC_ENCRYPT_MASK | TC_DES_BINDING_CBC_DECRYPT_MASK)
#define TC_DES_BINDING_CFB_MASK(bits)                                                              \
  (TC_DES_BINDING_MASK(CFB##bits##_ENCRYPT) | TC_DES_BINDING_MASK(CFB##bits##_DECRYPT))
#define TC_DES_BINDING_STREAM_MASK                                                                 \
  (TC_DES_BINDING_MASK(CTR) | TC_DES_BINDING_MASK(OFB) | TC_DES_BINDING_CFB_MASK(1) |              \
   TC_DES_BINDING_CFB_MASK(8) | TC_DES_BINDING_CFB_MASK(64))
#define TC_DES_BINDING_KEY_MASK                                                                    \
  (TC_DES_BINDING_BLOCK_MASK | TC_DES_BINDING_CBC_MASK | TC_DES_BINDING_STREAM_MASK)
#define TC_DES_PUBLIC_CFB(bits)                                                                    \
  (TC_DES_ENABLE_CFB##bits##_ENCRYPT || TC_DES_ENABLE_CFB##bits##_DECRYPT)
#define TC_DES_PUBLIC_CBC_ENCRYPT (TC_DES_ENABLE_CBC_ENCRYPT || TC_DES_ENABLE_CBC_ENCRYPT_INVERSE)
#define TC_DES_PUBLIC_CBC_DECRYPT (TC_DES_ENABLE_CBC_DECRYPT || TC_DES_ENABLE_CBC_DECRYPT_INVERSE)
#define TC_DES_PUBLIC                                                                              \
  (TC_ENABLE_DES &&                                                                                \
   (TC_DES_PUBLIC_ECB || TC_DES_PUBLIC_CBC || TC_DES_ENABLE_CTR || TC_DES_ENABLE_OFB ||            \
    TC_DES_PUBLIC_CFB(1) || TC_DES_PUBLIC_CFB(8) || TC_DES_PUBLIC_CFB(64)))
#if TC_ENABLE_DES && !TC_DES_PUBLIC && !TC_AN10922_HAVE_TDEA && !TC_DES_CMAC_KDF &&                \
    !TC_DES_CMAC_GENERATE_MASK && !TC_DES_CMAC_VERIFY_MASK && !TC_DES_ISO9797_MASK &&              \
    !TC_DES_BINDING_KEY_MASK
#error "DES requires at least one enabled mode or MAC"
#endif
/* A full DES-CMAC tag is one 8-byte block. A higher minimum would leave the
 * default DES-CMAC entry points with no accepted length. */
#if (TC_DES_CMAC_GENERATE_MASK || TC_DES_CMAC_VERIFY_MASK) && TC_MIN_TAG_LEN > 8
#error "TC_MIN_TAG_LEN above 8 requires TC_DES_ENABLE_CMAC=0"
#endif
/* KBKDF needs a PRF: HMAC with an enabled SHA, AES-CMAC or DES-CMAC. */
#if TC_ENABLE_KDF && !TC_KBKDF_HAVE_HMAC && !TC_AES_CMAC_KDF && !TC_DES_CMAC_KDF
#error                                                                                             \
    "TC_ENABLE_KDF needs a PRF: HMAC with an enabled SHA, TC_AES_CMAC_KDF_PROVIDER or TC_DES_CMAC_KDF_PROVIDER"
#endif

#endif
