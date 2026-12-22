/*
 * SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
/* Elliptic curves, point operations and arithmetic.
 * Configuration: docs/configuration.md. Contracts: docs/api.md. */
#ifndef TINY_CRYPTO_CONFIG_RESOLVING
#include "config.h"
#else

#ifndef TC_ENABLE_EC
#define TC_ENABLE_EC TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_EC_ENABLE_KEYGEN
#define TC_EC_ENABLE_KEYGEN TC_ENABLE_EC
#endif
#ifndef TC_EC_ENABLE_USE
#define TC_EC_ENABLE_USE TC_ENABLE_EC
#endif
#ifndef TC_EC_ENABLE_POINT_OPS
#define TC_EC_ENABLE_POINT_OPS TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#if TC_EC_ENABLE_POINT_OPS != 0 && TC_EC_ENABLE_POINT_OPS != 1
#error "TC_EC_ENABLE_POINT_OPS must be 0 or 1"
#endif
#if TC_EC_ENABLE_POINT_OPS && !TC_ENABLE_EC
#error "EC point operations require TC_ENABLE_EC"
#endif
#ifndef TC_EC_ENABLE_P256
#define TC_EC_ENABLE_P256 TC_PROFILE_VALUE(1, 1, 1, 1)
#endif
#ifndef TC_EC_ENABLE_P192
#define TC_EC_ENABLE_P192 TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#ifndef TC_EC_ENABLE_P384
#define TC_EC_ENABLE_P384 TC_PROFILE_VALUE(1, 1, 1, 1)
#endif
#ifndef TC_EC_ENABLE_P521
#define TC_EC_ENABLE_P521 TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#ifndef TC_EC_ENABLE_BRAINPOOL_P256
#define TC_EC_ENABLE_BRAINPOOL_P256 TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#ifndef TC_EC_ENABLE_BRAINPOOL_P384
#define TC_EC_ENABLE_BRAINPOOL_P384 TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#ifndef TC_EC_ENABLE_BRAINPOOL_P512
#define TC_EC_ENABLE_BRAINPOOL_P512 TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#ifndef TC_EC_SMALL
#define TC_EC_SMALL TC_PROFILE_VALUE(0, 1, 0, 0)
#endif
#if (TC_ENABLE_EC != 0 && TC_ENABLE_EC != 1) ||                                                    \
    (TC_EC_ENABLE_KEYGEN != 0 && TC_EC_ENABLE_KEYGEN != 1) ||                                      \
    (TC_EC_ENABLE_USE != 0 && TC_EC_ENABLE_USE != 1) ||                                            \
    (TC_EC_ENABLE_P192 != 0 && TC_EC_ENABLE_P192 != 1) ||                                          \
    (TC_EC_ENABLE_P256 != 0 && TC_EC_ENABLE_P256 != 1) ||                                          \
    (TC_EC_ENABLE_P384 != 0 && TC_EC_ENABLE_P384 != 1) ||                                          \
    (TC_EC_ENABLE_P521 != 0 && TC_EC_ENABLE_P521 != 1) ||                                          \
    (TC_EC_ENABLE_BRAINPOOL_P256 != 0 && TC_EC_ENABLE_BRAINPOOL_P256 != 1) ||                      \
    (TC_EC_ENABLE_BRAINPOOL_P384 != 0 && TC_EC_ENABLE_BRAINPOOL_P384 != 1) ||                      \
    (TC_EC_ENABLE_BRAINPOOL_P512 != 0 && TC_EC_ENABLE_BRAINPOOL_P512 != 1) ||                      \
    (TC_EC_SMALL != 0 && TC_EC_SMALL != 1)
#error "EC switches must be 0 or 1"
#endif
#if TC_ENABLE_EC && !TC_EC_ENABLE_P192 && !TC_EC_ENABLE_P256 && !TC_EC_ENABLE_P384 &&              \
    !TC_EC_ENABLE_P521 && !TC_EC_ENABLE_BRAINPOOL_P256 && !TC_EC_ENABLE_BRAINPOOL_P384 &&          \
    !TC_EC_ENABLE_BRAINPOOL_P512
#error "EC requires at least one curve"
#endif
/* One bit selects each curve. Value 128 follows the
 * curve switches. Each operation also follows the use or keygen gate. */
#define TC_EC_CURVE_P192_BIT 1
#define TC_EC_CURVE_P256_BIT 2
#define TC_EC_CURVE_P384_BIT 4
#define TC_EC_CURVE_P521_BIT 8
#define TC_EC_CURVE_BRAINPOOL_P256_BIT 16
#define TC_EC_CURVE_BRAINPOOL_P384_BIT 32
#define TC_EC_CURVE_BRAINPOOL_P512_BIT 64
#define TC_EC_ENABLED_CURVES                                                                       \
  ((TC_EC_ENABLE_P192 * TC_EC_CURVE_P192_BIT) | (TC_EC_ENABLE_P256 * TC_EC_CURVE_P256_BIT) |       \
   (TC_EC_ENABLE_P384 * TC_EC_CURVE_P384_BIT) | (TC_EC_ENABLE_P521 * TC_EC_CURVE_P521_BIT) |       \
   (TC_EC_ENABLE_BRAINPOOL_P256 * TC_EC_CURVE_BRAINPOOL_P256_BIT) |                                \
   (TC_EC_ENABLE_BRAINPOOL_P384 * TC_EC_CURVE_BRAINPOOL_P384_BIT) |                                \
   (TC_EC_ENABLE_BRAINPOOL_P512 * TC_EC_CURVE_BRAINPOOL_P512_BIT))
#define TC_EC_CURVE_SELECTION(mask) ((mask) == 128 ? TC_EC_ENABLED_CURVES : (mask))
#ifndef TC_EC_PUBLIC_CURVES
#define TC_EC_PUBLIC_CURVES 128
#endif
#if TC_EC_PUBLIC_CURVES < 0 || TC_EC_PUBLIC_CURVES > 128
#error "TC_EC_PUBLIC_CURVES must be a curve mask or 128"
#endif
#if TC_ENABLE_EC && TC_EC_ENABLE_USE &&                                                            \
    (TC_EC_CURVE_SELECTION(TC_EC_PUBLIC_CURVES) & ~TC_EC_ENABLED_CURVES)
#error "TC_EC_PUBLIC_CURVES selects a disabled curve"
#endif
#define TC_EC_PUBLIC_MASK                                                                          \
  (TC_ENABLE_EC && TC_EC_ENABLE_USE ? TC_EC_CURVE_SELECTION(TC_EC_PUBLIC_CURVES) : 0)
#ifndef TC_EC_VALIDATE_CURVES
#define TC_EC_VALIDATE_CURVES 128
#endif
#if TC_EC_VALIDATE_CURVES < 0 || TC_EC_VALIDATE_CURVES > 128
#error "TC_EC_VALIDATE_CURVES must be a curve mask or 128"
#endif
#if TC_ENABLE_EC && TC_EC_ENABLE_USE &&                                                            \
    (TC_EC_CURVE_SELECTION(TC_EC_VALIDATE_CURVES) & ~TC_EC_ENABLED_CURVES)
#error "TC_EC_VALIDATE_CURVES selects a disabled curve"
#endif
#define TC_EC_VALIDATE_MASK                                                                        \
  (TC_ENABLE_EC && TC_EC_ENABLE_USE ? TC_EC_CURVE_SELECTION(TC_EC_VALIDATE_CURVES) : 0)
#define TC_EC_CVC_CURVES                                                                           \
  ((TC_ENABLE_PIV_CVC_VERIFY_P256 * TC_EC_CURVE_P256_BIT) |                                        \
   (TC_ENABLE_PIV_CVC_VERIFY_P384 * TC_EC_CURVE_P384_BIT))
#if TC_EC_CVC_CURVES && (!TC_ENABLE_EC || (TC_EC_CVC_CURVES & ~TC_EC_ENABLED_CURVES))
#error "PIV CVC verification requires EC and the selected curves"
#endif
#if TC_PIV_CVC_VERIFY_STANDALONE
#define TC_EC_CVC_VALIDATE_MASK TC_EC_CVC_CURVES
#elif TC_PIV_CVC_VERIFY_BUNDLE
#define TC_EC_CVC_VALIDATE_MASK                                                                    \
  (TC_EC_VALIDATE_MASK & (TC_EC_CURVE_P256_BIT | TC_EC_CURVE_P384_BIT))
#else
#define TC_EC_CVC_VALIDATE_MASK 0
#endif
#ifndef TC_EC_ECDH_CURVES
#define TC_EC_ECDH_CURVES 128
#endif
#if TC_EC_ECDH_CURVES < 0 || TC_EC_ECDH_CURVES > 128
#error "TC_EC_ECDH_CURVES must be a curve mask or 128"
#endif
#if TC_ENABLE_EC && TC_EC_ENABLE_USE &&                                                            \
    (TC_EC_CURVE_SELECTION(TC_EC_ECDH_CURVES) & ~TC_EC_ENABLED_CURVES)
#error "TC_EC_ECDH_CURVES selects a disabled curve"
#endif
#define TC_EC_ECDH_MASK                                                                            \
  (TC_ENABLE_EC && TC_EC_ENABLE_USE ? TC_EC_CURVE_SELECTION(TC_EC_ECDH_CURVES) : 0)
#ifndef TC_EC_POINT_CURVES
#define TC_EC_POINT_CURVES 128
#endif
#if TC_EC_POINT_CURVES < 0 || TC_EC_POINT_CURVES > 128
#error "TC_EC_POINT_CURVES must be a curve mask or 128"
#endif
#if TC_ENABLE_EC && TC_EC_ENABLE_POINT_OPS &&                                                      \
    (TC_EC_CURVE_SELECTION(TC_EC_POINT_CURVES) & ~TC_EC_ENABLED_CURVES)
#error "TC_EC_POINT_CURVES selects a disabled curve"
#endif
#define TC_EC_POINT_MASK                                                                           \
  (TC_ENABLE_EC && TC_EC_ENABLE_POINT_OPS ? TC_EC_CURVE_SELECTION(TC_EC_POINT_CURVES) : 0)
#ifndef TC_EC_VERIFY_CURVES
#define TC_EC_VERIFY_CURVES 128
#endif
#if TC_EC_VERIFY_CURVES < 0 || TC_EC_VERIFY_CURVES > 128
#error "TC_EC_VERIFY_CURVES must be a curve mask or 128"
#endif
#if TC_ENABLE_EC && TC_EC_ENABLE_USE &&                                                            \
    (TC_EC_CURVE_SELECTION(TC_EC_VERIFY_CURVES) & ~TC_EC_ENABLED_CURVES)
#error "TC_EC_VERIFY_CURVES selects a disabled curve"
#endif
#define TC_EC_VERIFY_MASK                                                                          \
  (TC_ENABLE_EC && TC_EC_ENABLE_USE ? TC_EC_CURVE_SELECTION(TC_EC_VERIFY_CURVES) : 0)
#ifndef TC_EC_SIGN_RANDOM_CURVES
#define TC_EC_SIGN_RANDOM_CURVES 128
#endif
#if TC_EC_SIGN_RANDOM_CURVES < 0 || TC_EC_SIGN_RANDOM_CURVES > 128
#error "TC_EC_SIGN_RANDOM_CURVES must be a curve mask or 128"
#endif
#if TC_ENABLE_EC && TC_EC_ENABLE_USE &&                                                            \
    (TC_EC_CURVE_SELECTION(TC_EC_SIGN_RANDOM_CURVES) & ~TC_EC_ENABLED_CURVES)
#error "TC_EC_SIGN_RANDOM_CURVES selects a disabled curve"
#endif
#define TC_EC_SIGN_RANDOM_MASK                                                                     \
  (TC_ENABLE_EC && TC_EC_ENABLE_USE ? TC_EC_CURVE_SELECTION(TC_EC_SIGN_RANDOM_CURVES) : 0)
#ifndef TC_EC_SIGN_RFC6979_CURVES
#define TC_EC_SIGN_RFC6979_CURVES 128
#endif
#if TC_EC_SIGN_RFC6979_CURVES < 0 || TC_EC_SIGN_RFC6979_CURVES > 128
#error "TC_EC_SIGN_RFC6979_CURVES must be a curve mask or 128"
#endif
#if TC_ENABLE_EC && TC_EC_ENABLE_USE &&                                                            \
    (TC_EC_CURVE_SELECTION(TC_EC_SIGN_RFC6979_CURVES) & ~TC_EC_ENABLED_CURVES)
#error "TC_EC_SIGN_RFC6979_CURVES selects a disabled curve"
#endif
#ifndef TC_EC_RFC6979_SHA1_CURVES
#define TC_EC_RFC6979_SHA1_CURVES 128
#endif
#if TC_EC_RFC6979_SHA1_CURVES < 0 || TC_EC_RFC6979_SHA1_CURVES > 128
#error "TC_EC_RFC6979_SHA1_CURVES must be a curve mask or 128"
#endif
#ifndef TC_EC_RFC6979_SHA224_CURVES
#define TC_EC_RFC6979_SHA224_CURVES 128
#endif
#if TC_EC_RFC6979_SHA224_CURVES < 0 || TC_EC_RFC6979_SHA224_CURVES > 128
#error "TC_EC_RFC6979_SHA224_CURVES must be a curve mask or 128"
#endif
#ifndef TC_EC_RFC6979_SHA256_CURVES
#define TC_EC_RFC6979_SHA256_CURVES 128
#endif
#if TC_EC_RFC6979_SHA256_CURVES < 0 || TC_EC_RFC6979_SHA256_CURVES > 128
#error "TC_EC_RFC6979_SHA256_CURVES must be a curve mask or 128"
#endif
#ifndef TC_EC_RFC6979_SHA384_CURVES
#define TC_EC_RFC6979_SHA384_CURVES 128
#endif
#if TC_EC_RFC6979_SHA384_CURVES < 0 || TC_EC_RFC6979_SHA384_CURVES > 128
#error "TC_EC_RFC6979_SHA384_CURVES must be a curve mask or 128"
#endif
#ifndef TC_EC_RFC6979_SHA512_CURVES
#define TC_EC_RFC6979_SHA512_CURVES 128
#endif
#if TC_EC_RFC6979_SHA512_CURVES < 0 || TC_EC_RFC6979_SHA512_CURVES > 128
#error "TC_EC_RFC6979_SHA512_CURVES must be a curve mask or 128"
#endif
#define TC_EC_RFC6979_HASH_CURVES                                                                  \
  ((TC_ENABLE_SHA1 ? TC_EC_CURVE_SELECTION(TC_EC_RFC6979_SHA1_CURVES) : 0) |                       \
   (TC_ENABLE_SHA224 ? TC_EC_CURVE_SELECTION(TC_EC_RFC6979_SHA224_CURVES) : 0) |                   \
   (TC_ENABLE_SHA256 ? TC_EC_CURVE_SELECTION(TC_EC_RFC6979_SHA256_CURVES) : 0) |                   \
   (TC_ENABLE_SHA384 ? TC_EC_CURVE_SELECTION(TC_EC_RFC6979_SHA384_CURVES) : 0) |                   \
   (TC_ENABLE_SHA512 ? TC_EC_CURVE_SELECTION(TC_EC_RFC6979_SHA512_CURVES) : 0))
#define TC_EC_SIGN_RFC6979_MASK                                                                    \
  (TC_ENABLE_EC && TC_EC_ENABLE_USE ? TC_EC_CURVE_SELECTION(TC_EC_SIGN_RFC6979_CURVES) : 0)
#define TC_EC_SIGN_RFC6979_SUPPORTED (TC_EC_SIGN_RFC6979_MASK & TC_EC_RFC6979_HASH_CURVES)
#define TC_EC_SIGN_MASK (TC_EC_SIGN_RANDOM_MASK | TC_EC_SIGN_RFC6979_MASK)
#ifndef TC_EC_GENERATE_CURVES
#define TC_EC_GENERATE_CURVES 128
#endif
#if TC_EC_GENERATE_CURVES < 0 || TC_EC_GENERATE_CURVES > 128
#error "TC_EC_GENERATE_CURVES must be a curve mask or 128"
#endif
#if TC_ENABLE_EC && TC_EC_ENABLE_KEYGEN &&                                                         \
    (TC_EC_CURVE_SELECTION(TC_EC_GENERATE_CURVES) & ~TC_EC_ENABLED_CURVES)
#error "TC_EC_GENERATE_CURVES selects a disabled curve"
#endif
#define TC_EC_GENERATE_MASK                                                                        \
  (TC_ENABLE_EC && TC_EC_ENABLE_KEYGEN ? TC_EC_CURVE_SELECTION(TC_EC_GENERATE_CURVES) : 0)
#define TC_EC_PUBLIC_OPERATIONS                                                                    \
  (TC_EC_PUBLIC_MASK | TC_EC_VALIDATE_MASK | TC_EC_ECDH_MASK | TC_EC_VERIFY_MASK |                 \
   TC_EC_SIGN_MASK | TC_EC_GENERATE_MASK | TC_EC_POINT_MASK)
#if TC_ENABLE_EC && !(TC_EC_PUBLIC_OPERATIONS | TC_EC_CVC_VALIDATE_MASK)
#error "EC requires at least one enabled operation and curve"
#endif
/* EC limb width:
 *   TC_EC_WORD_MODE_AUTO - byte limbs with TC_EC_SMALL or on AVR, else 32-bit
 *     (default)
 *   TC_EC_WORD_MODE_WIDE - 64-bit limbs with a 128-bit product. Requires
 *     unsigned __int128.
 */
#define TC_EC_WORD_MODE_AUTO 1
#define TC_EC_WORD_MODE_WIDE 2
#ifndef TC_EC_WORD_MODE
#define TC_EC_WORD_MODE TC_EC_WORD_MODE_AUTO
#endif
#if TC_EC_WORD_MODE != TC_EC_WORD_MODE_AUTO && TC_EC_WORD_MODE != TC_EC_WORD_MODE_WIDE
#error "TC_EC_WORD_MODE must be TC_EC_WORD_MODE_AUTO or TC_EC_WORD_MODE_WIDE"
#endif
#if TC_EC_WORD_MODE == TC_EC_WORD_MODE_WIDE && (TC_EC_SMALL || !defined(__SIZEOF_INT128__))
#error "TC_EC_WORD_MODE_WIDE needs unsigned __int128 and excludes TC_EC_SMALL"
#endif
/* ECDSA verification scalar multiplication:
 *   TC_EC_VERIFY_MODE_SEQUENTIAL - two scalar multiplications, then one
 *     addition (default)
 *   TC_EC_VERIFY_MODE_SHAMIR - one joint double-and-add with G + Q precomputed
 */
#define TC_EC_VERIFY_MODE_SEQUENTIAL 1
#define TC_EC_VERIFY_MODE_SHAMIR 2
#ifndef TC_EC_VERIFY_MODE
#define TC_EC_VERIFY_MODE TC_EC_VERIFY_MODE_SEQUENTIAL
#endif
#if TC_EC_VERIFY_MODE != TC_EC_VERIFY_MODE_SEQUENTIAL &&                                           \
    TC_EC_VERIFY_MODE != TC_EC_VERIFY_MODE_SHAMIR
#error "TC_EC_VERIFY_MODE must be TC_EC_VERIFY_MODE_SEQUENTIAL or TC_EC_VERIFY_MODE_SHAMIR"
#endif
/* Montgomery multiplication for RSA and EC:
 *   TC_MP_MONTGOMERY_MODE_SEPARATED  - schoolbook product, then one reduction
 *     pass (default)
 *   TC_MP_MONTGOMERY_MODE_INTEGRATED - multiply and reduce limb by limb in one
 *     pass
 */
#define TC_MP_MONTGOMERY_MODE_SEPARATED 1
#define TC_MP_MONTGOMERY_MODE_INTEGRATED 2
#ifndef TC_MP_MONTGOMERY_MODE
#define TC_MP_MONTGOMERY_MODE TC_MP_MONTGOMERY_MODE_SEPARATED
#endif
#if TC_MP_MONTGOMERY_MODE != TC_MP_MONTGOMERY_MODE_SEPARATED &&                                    \
    TC_MP_MONTGOMERY_MODE != TC_MP_MONTGOMERY_MODE_INTEGRATED
#error "TC_MP_MONTGOMERY_MODE must be TC_MP_MONTGOMERY_MODE_SEPARATED or _INTEGRATED"
#endif
/* Verify each ECDSA signature before returning it, to catch faults during
 * signing. */
#ifndef TC_ECDSA_SIGN_VERIFY
#define TC_ECDSA_SIGN_VERIFY 1
#endif
#if TC_ECDSA_SIGN_VERIFY != 0 && TC_ECDSA_SIGN_VERIFY != 1
#error "TC_ECDSA_SIGN_VERIFY must be 0 or 1"
#endif

#endif
