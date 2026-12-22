/*
 * SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
/* KBKDF and HKDF operations.
 * Configuration: docs/configuration.md. Contracts: docs/api.md. */
#ifndef TINY_CRYPTO_CONFIG_RESOLVING
#include "config.h"
#else

/* SP 800-108r1 KBKDF over the enabled HMAC / CMAC PRFs (kdf.c). */
#ifndef TC_ENABLE_KDF
#define TC_ENABLE_KDF TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#if TC_ENABLE_KDF != 0 && TC_ENABLE_KDF != 1
#error "TC_ENABLE_KDF must be 0 or 1"
#endif
#ifndef TC_KBKDF_FIXED_INPUT_PUBLIC
#define TC_KBKDF_FIXED_INPUT_PUBLIC TC_ENABLE_KDF
#endif
#if TC_KBKDF_FIXED_INPUT_PUBLIC != 0 && TC_KBKDF_FIXED_INPUT_PUBLIC != 1
#error "TC_KBKDF_FIXED_INPUT_PUBLIC must be 0 or 1"
#endif
#ifndef TC_KBKDF_SHA1_COUNTER
#define TC_KBKDF_SHA1_COUNTER TC_ENABLE_SHA1
#endif
#ifndef TC_KBKDF_SHA1_FEEDBACK
#define TC_KBKDF_SHA1_FEEDBACK TC_ENABLE_SHA1
#endif
#ifndef TC_KBKDF_SHA1_PIPELINE
#define TC_KBKDF_SHA1_PIPELINE TC_ENABLE_SHA1
#endif
#ifndef TC_KBKDF_SHA224_COUNTER
#define TC_KBKDF_SHA224_COUNTER TC_ENABLE_SHA224
#endif
#ifndef TC_KBKDF_SHA224_FEEDBACK
#define TC_KBKDF_SHA224_FEEDBACK TC_ENABLE_SHA224
#endif
#ifndef TC_KBKDF_SHA224_PIPELINE
#define TC_KBKDF_SHA224_PIPELINE TC_ENABLE_SHA224
#endif
#ifndef TC_KBKDF_SHA256_COUNTER
#define TC_KBKDF_SHA256_COUNTER TC_ENABLE_SHA256
#endif
#ifndef TC_KBKDF_SHA256_FEEDBACK
#define TC_KBKDF_SHA256_FEEDBACK TC_ENABLE_SHA256
#endif
#ifndef TC_KBKDF_SHA256_PIPELINE
#define TC_KBKDF_SHA256_PIPELINE TC_ENABLE_SHA256
#endif
#ifndef TC_KBKDF_SHA384_COUNTER
#define TC_KBKDF_SHA384_COUNTER TC_ENABLE_SHA384
#endif
#ifndef TC_KBKDF_SHA384_FEEDBACK
#define TC_KBKDF_SHA384_FEEDBACK TC_ENABLE_SHA384
#endif
#ifndef TC_KBKDF_SHA384_PIPELINE
#define TC_KBKDF_SHA384_PIPELINE TC_ENABLE_SHA384
#endif
#ifndef TC_KBKDF_SHA512_COUNTER
#define TC_KBKDF_SHA512_COUNTER TC_ENABLE_SHA512
#endif
#ifndef TC_KBKDF_SHA512_FEEDBACK
#define TC_KBKDF_SHA512_FEEDBACK TC_ENABLE_SHA512
#endif
#ifndef TC_KBKDF_SHA512_PIPELINE
#define TC_KBKDF_SHA512_PIPELINE TC_ENABLE_SHA512
#endif
#define TC_KBKDF_HMAC_MODE(hash, mode)                                                             \
  (TC_ENABLE_KDF && TC_ENABLE_HMAC && TC_ENABLE_##hash && TC_KBKDF_##hash##_##mode)
#define TC_KBKDF_HMAC_HASH(hash)                                                                   \
  (TC_KBKDF_HMAC_MODE(hash, COUNTER) || TC_KBKDF_HMAC_MODE(hash, FEEDBACK) ||                      \
   TC_KBKDF_HMAC_MODE(hash, PIPELINE))
#define TC_KBKDF_HAVE_HMAC                                                                         \
  (TC_KBKDF_HMAC_HASH(SHA1) || TC_KBKDF_HMAC_HASH(SHA224) || TC_KBKDF_HMAC_HASH(SHA256) ||         \
   TC_KBKDF_HMAC_HASH(SHA384) || TC_KBKDF_HMAC_HASH(SHA512))
#define TC_KBKDF_HMAC_USES_MODE(mode)                                                              \
  (TC_KBKDF_HMAC_MODE(SHA1, mode) || TC_KBKDF_HMAC_MODE(SHA224, mode) ||                           \
   TC_KBKDF_HMAC_MODE(SHA256, mode) || TC_KBKDF_HMAC_MODE(SHA384, mode) ||                         \
   TC_KBKDF_HMAC_MODE(SHA512, mode))
#ifndef TC_ENABLE_CHACHA20
#define TC_ENABLE_CHACHA20 TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#if TC_ENABLE_CHACHA20 != 0 && TC_ENABLE_CHACHA20 != 1
#error "TC_ENABLE_CHACHA20 must be 0 or 1"
#endif
#ifndef TC_ENABLE_SALSA20
#define TC_ENABLE_SALSA20 TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#if TC_ENABLE_SALSA20 != 0 && TC_ENABLE_SALSA20 != 1
#error "TC_ENABLE_SALSA20 must be 0 or 1"
#endif
#ifndef TC_ENABLE_BLAKE2
#define TC_ENABLE_BLAKE2 TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#if TC_ENABLE_BLAKE2 != 0 && TC_ENABLE_BLAKE2 != 1
#error "TC_ENABLE_BLAKE2 must be 0 or 1"
#endif
#ifndef TC_ENABLE_PBKDF2
#define TC_ENABLE_PBKDF2 TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#if TC_ENABLE_PBKDF2 != 0 && TC_ENABLE_PBKDF2 != 1
#error "TC_ENABLE_PBKDF2 must be 0 or 1"
#endif
#if TC_ENABLE_PBKDF2 && !TC_ENABLE_HMAC
#error "PBKDF2 requires HMAC"
#endif

/* RFC 5869 HKDF over the enabled HMAC-SHA algorithms. */
#ifndef TC_ENABLE_HKDF
#define TC_ENABLE_HKDF TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_HKDF_SHA1_EXTRACT
#define TC_HKDF_SHA1_EXTRACT TC_ENABLE_SHA1
#endif
#ifndef TC_HKDF_SHA1_EXPAND
#define TC_HKDF_SHA1_EXPAND TC_ENABLE_SHA1
#endif
#ifndef TC_HKDF_SHA1_DERIVE
#define TC_HKDF_SHA1_DERIVE TC_ENABLE_SHA1
#endif
#ifndef TC_HKDF_SHA224_EXTRACT
#define TC_HKDF_SHA224_EXTRACT TC_ENABLE_SHA224
#endif
#ifndef TC_HKDF_SHA224_EXPAND
#define TC_HKDF_SHA224_EXPAND TC_ENABLE_SHA224
#endif
#ifndef TC_HKDF_SHA224_DERIVE
#define TC_HKDF_SHA224_DERIVE TC_ENABLE_SHA224
#endif
#ifndef TC_HKDF_SHA256_EXTRACT
#define TC_HKDF_SHA256_EXTRACT TC_ENABLE_SHA256
#endif
#ifndef TC_HKDF_SHA256_EXPAND
#define TC_HKDF_SHA256_EXPAND TC_ENABLE_SHA256
#endif
#ifndef TC_HKDF_SHA256_DERIVE
#define TC_HKDF_SHA256_DERIVE TC_ENABLE_SHA256
#endif
#ifndef TC_HKDF_SHA384_EXTRACT
#define TC_HKDF_SHA384_EXTRACT TC_ENABLE_SHA384
#endif
#ifndef TC_HKDF_SHA384_EXPAND
#define TC_HKDF_SHA384_EXPAND TC_ENABLE_SHA384
#endif
#ifndef TC_HKDF_SHA384_DERIVE
#define TC_HKDF_SHA384_DERIVE TC_ENABLE_SHA384
#endif
#ifndef TC_HKDF_SHA512_EXTRACT
#define TC_HKDF_SHA512_EXTRACT TC_ENABLE_SHA512
#endif
#ifndef TC_HKDF_SHA512_EXPAND
#define TC_HKDF_SHA512_EXPAND TC_ENABLE_SHA512
#endif
#ifndef TC_HKDF_SHA512_DERIVE
#define TC_HKDF_SHA512_DERIVE TC_ENABLE_SHA512
#endif
#define TC_HKDF_CAN_EXTRACT(hash)                                                                  \
  (TC_ENABLE_HKDF && TC_ENABLE_HMAC && TC_ENABLE_##hash && TC_HKDF_##hash##_EXTRACT)
#define TC_HKDF_CAN_EXPAND(hash)                                                                   \
  (TC_ENABLE_HKDF && TC_ENABLE_HMAC && TC_ENABLE_##hash && TC_HKDF_##hash##_EXPAND)
#define TC_HKDF_CAN_DERIVE(hash)                                                                   \
  (TC_ENABLE_HKDF && TC_ENABLE_HMAC && TC_ENABLE_##hash && TC_HKDF_##hash##_DERIVE)
#define TC_HKDF_FOR_HASH(hash)                                                                     \
  (TC_HKDF_CAN_EXTRACT(hash) || TC_HKDF_CAN_EXPAND(hash) || TC_HKDF_CAN_DERIVE(hash))
#define TC_HKDF_HAS_EXTRACT                                                                        \
  ((TC_HKDF_CAN_EXTRACT(SHA1) || TC_HKDF_CAN_DERIVE(SHA1)) ||                                      \
   (TC_HKDF_CAN_EXTRACT(SHA224) || TC_HKDF_CAN_DERIVE(SHA224)) ||                                  \
   (TC_HKDF_CAN_EXTRACT(SHA256) || TC_HKDF_CAN_DERIVE(SHA256)) ||                                  \
   (TC_HKDF_CAN_EXTRACT(SHA384) || TC_HKDF_CAN_DERIVE(SHA384)) ||                                  \
   (TC_HKDF_CAN_EXTRACT(SHA512) || TC_HKDF_CAN_DERIVE(SHA512)))
#define TC_HKDF_HAS_EXPAND                                                                         \
  ((TC_HKDF_CAN_EXPAND(SHA1) || TC_HKDF_CAN_DERIVE(SHA1)) ||                                       \
   (TC_HKDF_CAN_EXPAND(SHA224) || TC_HKDF_CAN_DERIVE(SHA224)) ||                                   \
   (TC_HKDF_CAN_EXPAND(SHA256) || TC_HKDF_CAN_DERIVE(SHA256)) ||                                   \
   (TC_HKDF_CAN_EXPAND(SHA384) || TC_HKDF_CAN_DERIVE(SHA384)) ||                                   \
   (TC_HKDF_CAN_EXPAND(SHA512) || TC_HKDF_CAN_DERIVE(SHA512)))
#if TC_ENABLE_HKDF != 0 && TC_ENABLE_HKDF != 1
#error "TC_ENABLE_HKDF must be 0 or 1"
#endif
#if TC_ENABLE_HKDF &&                                                                              \
    (!TC_ENABLE_HMAC || !(TC_ENABLE_SHA1 || TC_ENABLE_SHA224 || TC_ENABLE_SHA256 ||                \
                          TC_ENABLE_SHA384 || TC_ENABLE_SHA512))
#error "HKDF requires HMAC and an enabled SHA algorithm"
#endif
#if TC_ENABLE_HKDF && !(TC_HKDF_HAS_EXTRACT || TC_HKDF_HAS_EXPAND)
#error "HKDF requires at least one enabled operation"
#endif

#endif
