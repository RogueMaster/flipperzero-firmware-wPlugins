/*
 * SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
/* RSA modulus widths, padding and arithmetic.
 * Configuration: docs/configuration.md. Contracts: docs/api.md. */
#ifndef TINY_CRYPTO_CONFIG_RESOLVING
#include "config.h"
#else

#ifndef TC_ENABLE_RSA
#define TC_ENABLE_RSA TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_RSA_ENABLE_KEYGEN
#define TC_RSA_ENABLE_KEYGEN TC_ENABLE_RSA
#endif
#ifndef TC_RSA_ENABLE_USE
#define TC_RSA_ENABLE_USE TC_ENABLE_RSA
#endif
#ifndef TC_RSA_SMALL
#define TC_RSA_SMALL TC_PROFILE_VALUE(0, 1, 0, 0)
#endif
#ifndef TC_RSA_ENABLE_1024
#define TC_RSA_ENABLE_1024 TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#ifndef TC_RSA_ENABLE_2048
#define TC_RSA_ENABLE_2048 TC_PROFILE_VALUE(1, 1, 1, 1)
#endif
#ifndef TC_RSA_ENABLE_3072
#define TC_RSA_ENABLE_3072 TC_PROFILE_VALUE(1, 1, 1, 1)
#endif
#ifndef TC_RSA_ENABLE_4096
#define TC_RSA_ENABLE_4096 TC_PROFILE_VALUE(1, 1, 1, 1)
#endif
#if (TC_ENABLE_RSA != 0 && TC_ENABLE_RSA != 1) || (TC_RSA_SMALL != 0 && TC_RSA_SMALL != 1) ||      \
    (TC_RSA_ENABLE_KEYGEN != 0 && TC_RSA_ENABLE_KEYGEN != 1) ||                                    \
    (TC_RSA_ENABLE_USE != 0 && TC_RSA_ENABLE_USE != 1) ||                                          \
    (TC_RSA_ENABLE_1024 != 0 && TC_RSA_ENABLE_1024 != 1) ||                                        \
    (TC_RSA_ENABLE_2048 != 0 && TC_RSA_ENABLE_2048 != 1) ||                                        \
    (TC_RSA_ENABLE_3072 != 0 && TC_RSA_ENABLE_3072 != 1) ||                                        \
    (TC_RSA_ENABLE_4096 != 0 && TC_RSA_ENABLE_4096 != 1)
#error "RSA options must be 0 or 1"
#endif
#if TC_ENABLE_RSA &&                                                                               \
    !(TC_RSA_ENABLE_1024 || TC_RSA_ENABLE_2048 || TC_RSA_ENABLE_3072 || TC_RSA_ENABLE_4096)
#error "RSA requires at least one enabled modulus size"
#endif
/* RSA modulus bits follow numeric order in operation masks. */
#define TC_RSA_ENABLED_WIDTHS                                                                      \
  (TC_RSA_ENABLE_1024 | (TC_RSA_ENABLE_2048 << 1) | (TC_RSA_ENABLE_3072 << 2) |                    \
   (TC_RSA_ENABLE_4096 << 3))
#ifndef TC_RSA_GENERATE_BITS
#define TC_RSA_GENERATE_BITS 16
#endif
#if TC_RSA_GENERATE_BITS < 0 || TC_RSA_GENERATE_BITS > 16
#error "TC_RSA_GENERATE_BITS must be a modulus mask or 16"
#endif
#define TC_RSA_WIDTH_SELECTION(mask) ((mask) == 16 ? TC_RSA_ENABLED_WIDTHS : (mask))
#if TC_ENABLE_RSA && TC_RSA_ENABLE_KEYGEN &&                                                       \
    (TC_RSA_WIDTH_SELECTION(TC_RSA_GENERATE_BITS) & ~TC_RSA_ENABLED_WIDTHS)
#error "TC_RSA_GENERATE_BITS selects a disabled modulus width"
#endif
#define TC_RSA_GENERATE_MASK                                                                       \
  (TC_ENABLE_RSA && TC_RSA_ENABLE_KEYGEN ? TC_RSA_WIDTH_SELECTION(TC_RSA_GENERATE_BITS) : 0)
#ifndef TC_RSA_RAW_PUBLIC_BITS
#define TC_RSA_RAW_PUBLIC_BITS 16
#endif
#if TC_RSA_RAW_PUBLIC_BITS < 0 || TC_RSA_RAW_PUBLIC_BITS > 16
#error "TC_RSA_RAW_PUBLIC_BITS must be a modulus mask or 16"
#endif
/* An explicit operation mask can enable just that operation outside the
 * full-use build. */
#define TC_RSA_USE_BITS(bits)                                                                      \
  (TC_ENABLE_RSA ? ((bits) == 16 && !TC_RSA_ENABLE_USE ? 0 : TC_RSA_WIDTH_SELECTION(bits)) : 0)
#define TC_RSA_RAW_PUBLIC_MASK TC_RSA_USE_BITS(TC_RSA_RAW_PUBLIC_BITS)
#if TC_RSA_RAW_PUBLIC_MASK & ~TC_RSA_ENABLED_WIDTHS
#error "TC_RSA_RAW_PUBLIC_BITS selects a disabled modulus width"
#endif
#ifndef TC_RSA_ENCODE_V15_SHA1_BITS
#define TC_RSA_ENCODE_V15_SHA1_BITS 16
#endif
#ifndef TC_RSA_ENCODE_V15_SHA224_BITS
#define TC_RSA_ENCODE_V15_SHA224_BITS 16
#endif
#ifndef TC_RSA_ENCODE_V15_SHA256_BITS
#define TC_RSA_ENCODE_V15_SHA256_BITS 16
#endif
#ifndef TC_RSA_ENCODE_V15_SHA384_BITS
#define TC_RSA_ENCODE_V15_SHA384_BITS 16
#endif
#ifndef TC_RSA_ENCODE_V15_SHA512_BITS
#define TC_RSA_ENCODE_V15_SHA512_BITS 16
#endif
#if TC_RSA_ENCODE_V15_SHA1_BITS < 0 || TC_RSA_ENCODE_V15_SHA1_BITS > 16 ||                         \
    TC_RSA_ENCODE_V15_SHA224_BITS < 0 || TC_RSA_ENCODE_V15_SHA224_BITS > 16 ||                     \
    TC_RSA_ENCODE_V15_SHA256_BITS < 0 || TC_RSA_ENCODE_V15_SHA256_BITS > 16 ||                     \
    TC_RSA_ENCODE_V15_SHA384_BITS < 0 || TC_RSA_ENCODE_V15_SHA384_BITS > 16 ||                     \
    TC_RSA_ENCODE_V15_SHA512_BITS < 0 || TC_RSA_ENCODE_V15_SHA512_BITS > 16
#error "Invalid RSA v1.5 encoder modulus mask"
#endif
#define TC_RSA_ENCODE_V15_FOR(hash) TC_RSA_USE_BITS(TC_RSA_ENCODE_V15_##hash##_BITS)
#define TC_RSA_ENCODE_V15_MASK                                                                     \
  (TC_RSA_ENCODE_V15_FOR(SHA1) | TC_RSA_ENCODE_V15_FOR(SHA224) | TC_RSA_ENCODE_V15_FOR(SHA256) |   \
   TC_RSA_ENCODE_V15_FOR(SHA384) | TC_RSA_ENCODE_V15_FOR(SHA512))
#if TC_RSA_ENCODE_V15_MASK & ~TC_RSA_ENABLED_WIDTHS
#error "RSA v1.5 encoder selects a disabled modulus width"
#endif
/* Hash-pair bits are ordered by message hash, then MGF1 hash, from SHA-1
 * through SHA-512. The next bit selects every available pair in the full
 * RSA profile. Explicit masks can enable a narrow operation. */
#define TC_RSA_HASH_PAIR_ALL 33554432UL
#define TC_RSA_HASH_PAIRS_AVAILABLE                                                                \
  (0x1ffffffUL & ~((TC_ENABLE_SHA1 ? 0 : 0x010843fUL) | (TC_ENABLE_SHA224 ? 0 : 0x0210be2UL) |     \
                   (TC_ENABLE_SHA256 ? 0 : 0x0427c84UL) | (TC_ENABLE_SHA384 ? 0 : 0x08fa108UL) |   \
                   (TC_ENABLE_SHA512 ? 0 : 0x1f84210UL)))
#define TC_RSA_USE_HASH_PAIRS(pairs, width)                                                        \
  (TC_ENABLE_RSA ? ((pairs) == TC_RSA_HASH_PAIR_ALL                                                \
                        ? (TC_RSA_ENABLE_USE && (TC_RSA_ENABLED_WIDTHS & (width))                  \
                               ? TC_RSA_HASH_PAIRS_AVAILABLE                                       \
                               : 0)                                                                \
                        : (pairs))                                                                 \
                 : 0)
#define TC_RSA_HASH_PAIRS_FOR(operation, width, flag)                                              \
  TC_RSA_USE_HASH_PAIRS(TC_RSA_##operation##_##width##_PAIRS, flag)
#define TC_RSA_HASH_PAIR_WIDTHS(operation)                                                         \
  ((TC_RSA_HASH_PAIRS_FOR(operation, 1024, 1) ? 1 : 0) |                                           \
   (TC_RSA_HASH_PAIRS_FOR(operation, 2048, 2) ? 2 : 0) |                                           \
   (TC_RSA_HASH_PAIRS_FOR(operation, 3072, 4) ? 4 : 0) |                                           \
   (TC_RSA_HASH_PAIRS_FOR(operation, 4096, 8) ? 8 : 0))
#define TC_RSA_HASH_PAIRS_ALL_WIDTHS(operation)                                                    \
  (TC_RSA_HASH_PAIRS_FOR(operation, 1024, 1) | TC_RSA_HASH_PAIRS_FOR(operation, 2048, 2) |         \
   TC_RSA_HASH_PAIRS_FOR(operation, 3072, 4) | TC_RSA_HASH_PAIRS_FOR(operation, 4096, 8))

/* RSA-1024 has no room for the two SHA-512 digests and framing bytes.
 * Preserve the unrestricted profile's runtime parameter validation. */
#ifndef TC_RSA_OAEP_ENCRYPT_1024_PAIRS
#define TC_RSA_OAEP_ENCRYPT_1024_PAIRS TC_RSA_HASH_PAIR_ALL
#endif
#ifndef TC_RSA_OAEP_ENCRYPT_2048_PAIRS
#define TC_RSA_OAEP_ENCRYPT_2048_PAIRS TC_RSA_HASH_PAIR_ALL
#endif
#ifndef TC_RSA_OAEP_ENCRYPT_3072_PAIRS
#define TC_RSA_OAEP_ENCRYPT_3072_PAIRS TC_RSA_HASH_PAIR_ALL
#endif
#ifndef TC_RSA_OAEP_ENCRYPT_4096_PAIRS
#define TC_RSA_OAEP_ENCRYPT_4096_PAIRS TC_RSA_HASH_PAIR_ALL
#endif
#if TC_RSA_OAEP_ENCRYPT_1024_PAIRS < 0 || TC_RSA_OAEP_ENCRYPT_1024_PAIRS > TC_RSA_HASH_PAIR_ALL || \
    TC_RSA_OAEP_ENCRYPT_2048_PAIRS < 0 || TC_RSA_OAEP_ENCRYPT_2048_PAIRS > TC_RSA_HASH_PAIR_ALL || \
    TC_RSA_OAEP_ENCRYPT_3072_PAIRS < 0 || TC_RSA_OAEP_ENCRYPT_3072_PAIRS > TC_RSA_HASH_PAIR_ALL || \
    TC_RSA_OAEP_ENCRYPT_4096_PAIRS < 0 || TC_RSA_OAEP_ENCRYPT_4096_PAIRS > TC_RSA_HASH_PAIR_ALL
#error "Invalid OAEP ENCRYPT hash-pair mask"
#endif
#define TC_RSA_OAEP_ENCRYPT_MASK TC_RSA_HASH_PAIR_WIDTHS(OAEP_ENCRYPT)
#if TC_RSA_OAEP_ENCRYPT_MASK & ~TC_RSA_ENABLED_WIDTHS
#error "RSA OAEP ENCRYPT selects a disabled modulus width"
#endif
#if TC_RSA_HASH_PAIRS_ALL_WIDTHS(OAEP_ENCRYPT) & ~TC_RSA_HASH_PAIRS_AVAILABLE
#error "RSA OAEP ENCRYPT selects a disabled hash"
#endif

#if TC_RSA_ENABLE_1024 && TC_RSA_OAEP_ENCRYPT_1024_PAIRS != TC_RSA_HASH_PAIR_ALL &&                \
    (TC_RSA_OAEP_ENCRYPT_1024_PAIRS & (31UL << 20))
#error "RSA-1024 OAEP requires a message digest shorter than SHA-512"
#endif

#ifndef TC_RSA_OAEP_DECRYPT_FULL_1024_PAIRS
#define TC_RSA_OAEP_DECRYPT_FULL_1024_PAIRS TC_RSA_HASH_PAIR_ALL
#endif
#ifndef TC_RSA_OAEP_DECRYPT_FULL_2048_PAIRS
#define TC_RSA_OAEP_DECRYPT_FULL_2048_PAIRS TC_RSA_HASH_PAIR_ALL
#endif
#ifndef TC_RSA_OAEP_DECRYPT_FULL_3072_PAIRS
#define TC_RSA_OAEP_DECRYPT_FULL_3072_PAIRS TC_RSA_HASH_PAIR_ALL
#endif
#ifndef TC_RSA_OAEP_DECRYPT_FULL_4096_PAIRS
#define TC_RSA_OAEP_DECRYPT_FULL_4096_PAIRS TC_RSA_HASH_PAIR_ALL
#endif
#if TC_RSA_OAEP_DECRYPT_FULL_1024_PAIRS < 0 ||                                                     \
    TC_RSA_OAEP_DECRYPT_FULL_1024_PAIRS > TC_RSA_HASH_PAIR_ALL ||                                  \
    TC_RSA_OAEP_DECRYPT_FULL_2048_PAIRS < 0 ||                                                     \
    TC_RSA_OAEP_DECRYPT_FULL_2048_PAIRS > TC_RSA_HASH_PAIR_ALL ||                                  \
    TC_RSA_OAEP_DECRYPT_FULL_3072_PAIRS < 0 ||                                                     \
    TC_RSA_OAEP_DECRYPT_FULL_3072_PAIRS > TC_RSA_HASH_PAIR_ALL ||                                  \
    TC_RSA_OAEP_DECRYPT_FULL_4096_PAIRS < 0 ||                                                     \
    TC_RSA_OAEP_DECRYPT_FULL_4096_PAIRS > TC_RSA_HASH_PAIR_ALL
#error "Invalid OAEP DECRYPT FULL hash-pair mask"
#endif
#define TC_RSA_OAEP_DECRYPT_FULL_MASK TC_RSA_HASH_PAIR_WIDTHS(OAEP_DECRYPT_FULL)
#if TC_RSA_OAEP_DECRYPT_FULL_MASK & ~TC_RSA_ENABLED_WIDTHS
#error "RSA OAEP DECRYPT FULL selects a disabled modulus width"
#endif
#if TC_RSA_HASH_PAIRS_ALL_WIDTHS(OAEP_DECRYPT_FULL) & ~TC_RSA_HASH_PAIRS_AVAILABLE
#error "RSA OAEP DECRYPT FULL selects a disabled hash"
#endif

#if TC_RSA_ENABLE_1024 && TC_RSA_OAEP_DECRYPT_FULL_1024_PAIRS != TC_RSA_HASH_PAIR_ALL &&           \
    (TC_RSA_OAEP_DECRYPT_FULL_1024_PAIRS & (31UL << 20))
#error "RSA-1024 OAEP requires a message digest shorter than SHA-512"
#endif

#ifndef TC_RSA_OAEP_DECRYPT_CRT_1024_PAIRS
#define TC_RSA_OAEP_DECRYPT_CRT_1024_PAIRS TC_RSA_HASH_PAIR_ALL
#endif
#ifndef TC_RSA_OAEP_DECRYPT_CRT_2048_PAIRS
#define TC_RSA_OAEP_DECRYPT_CRT_2048_PAIRS TC_RSA_HASH_PAIR_ALL
#endif
#ifndef TC_RSA_OAEP_DECRYPT_CRT_3072_PAIRS
#define TC_RSA_OAEP_DECRYPT_CRT_3072_PAIRS TC_RSA_HASH_PAIR_ALL
#endif
#ifndef TC_RSA_OAEP_DECRYPT_CRT_4096_PAIRS
#define TC_RSA_OAEP_DECRYPT_CRT_4096_PAIRS TC_RSA_HASH_PAIR_ALL
#endif
#if TC_RSA_OAEP_DECRYPT_CRT_1024_PAIRS < 0 ||                                                      \
    TC_RSA_OAEP_DECRYPT_CRT_1024_PAIRS > TC_RSA_HASH_PAIR_ALL ||                                   \
    TC_RSA_OAEP_DECRYPT_CRT_2048_PAIRS < 0 ||                                                      \
    TC_RSA_OAEP_DECRYPT_CRT_2048_PAIRS > TC_RSA_HASH_PAIR_ALL ||                                   \
    TC_RSA_OAEP_DECRYPT_CRT_3072_PAIRS < 0 ||                                                      \
    TC_RSA_OAEP_DECRYPT_CRT_3072_PAIRS > TC_RSA_HASH_PAIR_ALL ||                                   \
    TC_RSA_OAEP_DECRYPT_CRT_4096_PAIRS < 0 ||                                                      \
    TC_RSA_OAEP_DECRYPT_CRT_4096_PAIRS > TC_RSA_HASH_PAIR_ALL
#error "Invalid OAEP DECRYPT CRT hash-pair mask"
#endif
#define TC_RSA_OAEP_DECRYPT_CRT_MASK TC_RSA_HASH_PAIR_WIDTHS(OAEP_DECRYPT_CRT)
#if TC_RSA_OAEP_DECRYPT_CRT_MASK & ~TC_RSA_ENABLED_WIDTHS
#error "RSA OAEP DECRYPT CRT selects a disabled modulus width"
#endif
#if TC_RSA_HASH_PAIRS_ALL_WIDTHS(OAEP_DECRYPT_CRT) & ~TC_RSA_HASH_PAIRS_AVAILABLE
#error "RSA OAEP DECRYPT CRT selects a disabled hash"
#endif

#if TC_RSA_ENABLE_1024 && TC_RSA_OAEP_DECRYPT_CRT_1024_PAIRS != TC_RSA_HASH_PAIR_ALL &&            \
    (TC_RSA_OAEP_DECRYPT_CRT_1024_PAIRS & (31UL << 20))
#error "RSA-1024 OAEP requires a message digest shorter than SHA-512"
#endif

#define TC_RSA_OAEP_DECRYPT_MASK (TC_RSA_OAEP_DECRYPT_FULL_MASK | TC_RSA_OAEP_DECRYPT_CRT_MASK)
#define TC_RSA_OAEP_MASK (TC_RSA_OAEP_ENCRYPT_MASK | TC_RSA_OAEP_DECRYPT_MASK)

#ifndef TC_RSA_PSS_ENCODE_1024_PAIRS
#define TC_RSA_PSS_ENCODE_1024_PAIRS TC_RSA_HASH_PAIR_ALL
#endif
#ifndef TC_RSA_PSS_ENCODE_2048_PAIRS
#define TC_RSA_PSS_ENCODE_2048_PAIRS TC_RSA_HASH_PAIR_ALL
#endif
#ifndef TC_RSA_PSS_ENCODE_3072_PAIRS
#define TC_RSA_PSS_ENCODE_3072_PAIRS TC_RSA_HASH_PAIR_ALL
#endif
#ifndef TC_RSA_PSS_ENCODE_4096_PAIRS
#define TC_RSA_PSS_ENCODE_4096_PAIRS TC_RSA_HASH_PAIR_ALL
#endif
#if TC_RSA_PSS_ENCODE_1024_PAIRS < 0 || TC_RSA_PSS_ENCODE_1024_PAIRS > TC_RSA_HASH_PAIR_ALL ||     \
    TC_RSA_PSS_ENCODE_2048_PAIRS < 0 || TC_RSA_PSS_ENCODE_2048_PAIRS > TC_RSA_HASH_PAIR_ALL ||     \
    TC_RSA_PSS_ENCODE_3072_PAIRS < 0 || TC_RSA_PSS_ENCODE_3072_PAIRS > TC_RSA_HASH_PAIR_ALL ||     \
    TC_RSA_PSS_ENCODE_4096_PAIRS < 0 || TC_RSA_PSS_ENCODE_4096_PAIRS > TC_RSA_HASH_PAIR_ALL
#error "Invalid PSS ENCODE hash-pair mask"
#endif
#define TC_RSA_PSS_ENCODE_MASK TC_RSA_HASH_PAIR_WIDTHS(PSS_ENCODE)
#if TC_RSA_PSS_ENCODE_MASK & ~TC_RSA_ENABLED_WIDTHS
#error "RSA PSS ENCODE selects a disabled modulus width"
#endif
#if TC_RSA_HASH_PAIRS_ALL_WIDTHS(PSS_ENCODE) & ~TC_RSA_HASH_PAIRS_AVAILABLE
#error "RSA PSS ENCODE selects a disabled hash"
#endif

#ifndef TC_RSA_PSS_VERIFY_1024_PAIRS
#define TC_RSA_PSS_VERIFY_1024_PAIRS TC_RSA_HASH_PAIR_ALL
#endif
#ifndef TC_RSA_PSS_VERIFY_2048_PAIRS
#define TC_RSA_PSS_VERIFY_2048_PAIRS TC_RSA_HASH_PAIR_ALL
#endif
#ifndef TC_RSA_PSS_VERIFY_3072_PAIRS
#define TC_RSA_PSS_VERIFY_3072_PAIRS TC_RSA_HASH_PAIR_ALL
#endif
#ifndef TC_RSA_PSS_VERIFY_4096_PAIRS
#define TC_RSA_PSS_VERIFY_4096_PAIRS TC_RSA_HASH_PAIR_ALL
#endif
#if TC_RSA_PSS_VERIFY_1024_PAIRS < 0 || TC_RSA_PSS_VERIFY_1024_PAIRS > TC_RSA_HASH_PAIR_ALL ||     \
    TC_RSA_PSS_VERIFY_2048_PAIRS < 0 || TC_RSA_PSS_VERIFY_2048_PAIRS > TC_RSA_HASH_PAIR_ALL ||     \
    TC_RSA_PSS_VERIFY_3072_PAIRS < 0 || TC_RSA_PSS_VERIFY_3072_PAIRS > TC_RSA_HASH_PAIR_ALL ||     \
    TC_RSA_PSS_VERIFY_4096_PAIRS < 0 || TC_RSA_PSS_VERIFY_4096_PAIRS > TC_RSA_HASH_PAIR_ALL
#error "Invalid PSS VERIFY hash-pair mask"
#endif
#define TC_RSA_PSS_VERIFY_MASK TC_RSA_HASH_PAIR_WIDTHS(PSS_VERIFY)
#if TC_RSA_PSS_VERIFY_MASK & ~TC_RSA_ENABLED_WIDTHS
#error "RSA PSS VERIFY selects a disabled modulus width"
#endif
#if TC_RSA_HASH_PAIRS_ALL_WIDTHS(PSS_VERIFY) & ~TC_RSA_HASH_PAIRS_AVAILABLE
#error "RSA PSS VERIFY selects a disabled hash"
#endif

#ifndef TC_RSA_PSS_VERIFY_PREPARED_1024_PAIRS
#define TC_RSA_PSS_VERIFY_PREPARED_1024_PAIRS TC_RSA_HASH_PAIR_ALL
#endif
#ifndef TC_RSA_PSS_VERIFY_PREPARED_2048_PAIRS
#define TC_RSA_PSS_VERIFY_PREPARED_2048_PAIRS TC_RSA_HASH_PAIR_ALL
#endif
#ifndef TC_RSA_PSS_VERIFY_PREPARED_3072_PAIRS
#define TC_RSA_PSS_VERIFY_PREPARED_3072_PAIRS TC_RSA_HASH_PAIR_ALL
#endif
#ifndef TC_RSA_PSS_VERIFY_PREPARED_4096_PAIRS
#define TC_RSA_PSS_VERIFY_PREPARED_4096_PAIRS TC_RSA_HASH_PAIR_ALL
#endif
#if TC_RSA_PSS_VERIFY_PREPARED_1024_PAIRS < 0 ||                                                   \
    TC_RSA_PSS_VERIFY_PREPARED_1024_PAIRS > TC_RSA_HASH_PAIR_ALL ||                                \
    TC_RSA_PSS_VERIFY_PREPARED_2048_PAIRS < 0 ||                                                   \
    TC_RSA_PSS_VERIFY_PREPARED_2048_PAIRS > TC_RSA_HASH_PAIR_ALL ||                                \
    TC_RSA_PSS_VERIFY_PREPARED_3072_PAIRS < 0 ||                                                   \
    TC_RSA_PSS_VERIFY_PREPARED_3072_PAIRS > TC_RSA_HASH_PAIR_ALL ||                                \
    TC_RSA_PSS_VERIFY_PREPARED_4096_PAIRS < 0 ||                                                   \
    TC_RSA_PSS_VERIFY_PREPARED_4096_PAIRS > TC_RSA_HASH_PAIR_ALL
#error "Invalid PSS VERIFY PREPARED hash-pair mask"
#endif
#define TC_RSA_PSS_VERIFY_PREPARED_MASK TC_RSA_HASH_PAIR_WIDTHS(PSS_VERIFY_PREPARED)
#if TC_RSA_PSS_VERIFY_PREPARED_MASK & ~TC_RSA_ENABLED_WIDTHS
#error "RSA PSS VERIFY PREPARED selects a disabled modulus width"
#endif
#if TC_RSA_HASH_PAIRS_ALL_WIDTHS(PSS_VERIFY_PREPARED) & ~TC_RSA_HASH_PAIRS_AVAILABLE
#error "RSA PSS VERIFY PREPARED selects a disabled hash"
#endif

#ifndef TC_RSA_PSS_SIGN_FULL_1024_PAIRS
#define TC_RSA_PSS_SIGN_FULL_1024_PAIRS TC_RSA_HASH_PAIR_ALL
#endif
#ifndef TC_RSA_PSS_SIGN_FULL_2048_PAIRS
#define TC_RSA_PSS_SIGN_FULL_2048_PAIRS TC_RSA_HASH_PAIR_ALL
#endif
#ifndef TC_RSA_PSS_SIGN_FULL_3072_PAIRS
#define TC_RSA_PSS_SIGN_FULL_3072_PAIRS TC_RSA_HASH_PAIR_ALL
#endif
#ifndef TC_RSA_PSS_SIGN_FULL_4096_PAIRS
#define TC_RSA_PSS_SIGN_FULL_4096_PAIRS TC_RSA_HASH_PAIR_ALL
#endif
#if TC_RSA_PSS_SIGN_FULL_1024_PAIRS < 0 ||                                                         \
    TC_RSA_PSS_SIGN_FULL_1024_PAIRS > TC_RSA_HASH_PAIR_ALL ||                                      \
    TC_RSA_PSS_SIGN_FULL_2048_PAIRS < 0 ||                                                         \
    TC_RSA_PSS_SIGN_FULL_2048_PAIRS > TC_RSA_HASH_PAIR_ALL ||                                      \
    TC_RSA_PSS_SIGN_FULL_3072_PAIRS < 0 ||                                                         \
    TC_RSA_PSS_SIGN_FULL_3072_PAIRS > TC_RSA_HASH_PAIR_ALL ||                                      \
    TC_RSA_PSS_SIGN_FULL_4096_PAIRS < 0 || TC_RSA_PSS_SIGN_FULL_4096_PAIRS > TC_RSA_HASH_PAIR_ALL
#error "Invalid PSS SIGN FULL hash-pair mask"
#endif
#define TC_RSA_PSS_SIGN_FULL_MASK TC_RSA_HASH_PAIR_WIDTHS(PSS_SIGN_FULL)
#if TC_RSA_PSS_SIGN_FULL_MASK & ~TC_RSA_ENABLED_WIDTHS
#error "RSA PSS SIGN FULL selects a disabled modulus width"
#endif
#if TC_RSA_HASH_PAIRS_ALL_WIDTHS(PSS_SIGN_FULL) & ~TC_RSA_HASH_PAIRS_AVAILABLE
#error "RSA PSS SIGN FULL selects a disabled hash"
#endif

#ifndef TC_RSA_PSS_SIGN_CRT_1024_PAIRS
#define TC_RSA_PSS_SIGN_CRT_1024_PAIRS TC_RSA_HASH_PAIR_ALL
#endif
#ifndef TC_RSA_PSS_SIGN_CRT_2048_PAIRS
#define TC_RSA_PSS_SIGN_CRT_2048_PAIRS TC_RSA_HASH_PAIR_ALL
#endif
#ifndef TC_RSA_PSS_SIGN_CRT_3072_PAIRS
#define TC_RSA_PSS_SIGN_CRT_3072_PAIRS TC_RSA_HASH_PAIR_ALL
#endif
#ifndef TC_RSA_PSS_SIGN_CRT_4096_PAIRS
#define TC_RSA_PSS_SIGN_CRT_4096_PAIRS TC_RSA_HASH_PAIR_ALL
#endif
#if TC_RSA_PSS_SIGN_CRT_1024_PAIRS < 0 || TC_RSA_PSS_SIGN_CRT_1024_PAIRS > TC_RSA_HASH_PAIR_ALL || \
    TC_RSA_PSS_SIGN_CRT_2048_PAIRS < 0 || TC_RSA_PSS_SIGN_CRT_2048_PAIRS > TC_RSA_HASH_PAIR_ALL || \
    TC_RSA_PSS_SIGN_CRT_3072_PAIRS < 0 || TC_RSA_PSS_SIGN_CRT_3072_PAIRS > TC_RSA_HASH_PAIR_ALL || \
    TC_RSA_PSS_SIGN_CRT_4096_PAIRS < 0 || TC_RSA_PSS_SIGN_CRT_4096_PAIRS > TC_RSA_HASH_PAIR_ALL
#error "Invalid PSS SIGN CRT hash-pair mask"
#endif
#define TC_RSA_PSS_SIGN_CRT_MASK TC_RSA_HASH_PAIR_WIDTHS(PSS_SIGN_CRT)
#if TC_RSA_PSS_SIGN_CRT_MASK & ~TC_RSA_ENABLED_WIDTHS
#error "RSA PSS SIGN CRT selects a disabled modulus width"
#endif
#if TC_RSA_HASH_PAIRS_ALL_WIDTHS(PSS_SIGN_CRT) & ~TC_RSA_HASH_PAIRS_AVAILABLE
#error "RSA PSS SIGN CRT selects a disabled hash"
#endif

#define TC_RSA_PSS_VERIFICATION_MASK (TC_RSA_PSS_VERIFY_MASK | TC_RSA_PSS_VERIFY_PREPARED_MASK)
#define TC_RSA_PSS_SIGN_MASK (TC_RSA_PSS_SIGN_FULL_MASK | TC_RSA_PSS_SIGN_CRT_MASK)
#define TC_RSA_PSS_MASK                                                                            \
  (TC_RSA_PSS_ENCODE_MASK | TC_RSA_PSS_VERIFICATION_MASK | TC_RSA_PSS_SIGN_MASK)

#ifndef TC_RSA_VERIFY_V15_SHA1_BITS
#define TC_RSA_VERIFY_V15_SHA1_BITS 16
#endif
#ifndef TC_RSA_VERIFY_V15_SHA224_BITS
#define TC_RSA_VERIFY_V15_SHA224_BITS 16
#endif
#ifndef TC_RSA_VERIFY_V15_SHA256_BITS
#define TC_RSA_VERIFY_V15_SHA256_BITS 16
#endif
#ifndef TC_RSA_VERIFY_V15_SHA384_BITS
#define TC_RSA_VERIFY_V15_SHA384_BITS 16
#endif
#ifndef TC_RSA_VERIFY_V15_SHA512_BITS
#define TC_RSA_VERIFY_V15_SHA512_BITS 16
#endif
#if TC_RSA_VERIFY_V15_SHA1_BITS < 0 || TC_RSA_VERIFY_V15_SHA1_BITS > 16 ||                         \
    TC_RSA_VERIFY_V15_SHA224_BITS < 0 || TC_RSA_VERIFY_V15_SHA224_BITS > 16 ||                     \
    TC_RSA_VERIFY_V15_SHA256_BITS < 0 || TC_RSA_VERIFY_V15_SHA256_BITS > 16 ||                     \
    TC_RSA_VERIFY_V15_SHA384_BITS < 0 || TC_RSA_VERIFY_V15_SHA384_BITS > 16 ||                     \
    TC_RSA_VERIFY_V15_SHA512_BITS < 0 || TC_RSA_VERIFY_V15_SHA512_BITS > 16
#error "Invalid RSA VERIFY_V15 modulus mask"
#endif
#define TC_RSA_VERIFY_V15_FOR(hash) TC_RSA_USE_BITS(TC_RSA_VERIFY_V15_##hash##_BITS)
#define TC_RSA_VERIFY_V15_MASK                                                                     \
  (TC_RSA_VERIFY_V15_FOR(SHA1) | TC_RSA_VERIFY_V15_FOR(SHA224) | TC_RSA_VERIFY_V15_FOR(SHA256) |   \
   TC_RSA_VERIFY_V15_FOR(SHA384) | TC_RSA_VERIFY_V15_FOR(SHA512))
#if TC_RSA_VERIFY_V15_MASK & ~TC_RSA_ENABLED_WIDTHS
#error "RSA VERIFY_V15 selects a disabled modulus width"
#endif
#ifndef TC_RSA_VERIFY_V15_PREPARED_SHA1_BITS
#define TC_RSA_VERIFY_V15_PREPARED_SHA1_BITS 16
#endif
#ifndef TC_RSA_VERIFY_V15_PREPARED_SHA224_BITS
#define TC_RSA_VERIFY_V15_PREPARED_SHA224_BITS 16
#endif
#ifndef TC_RSA_VERIFY_V15_PREPARED_SHA256_BITS
#define TC_RSA_VERIFY_V15_PREPARED_SHA256_BITS 16
#endif
#ifndef TC_RSA_VERIFY_V15_PREPARED_SHA384_BITS
#define TC_RSA_VERIFY_V15_PREPARED_SHA384_BITS 16
#endif
#ifndef TC_RSA_VERIFY_V15_PREPARED_SHA512_BITS
#define TC_RSA_VERIFY_V15_PREPARED_SHA512_BITS 16
#endif
#if TC_RSA_VERIFY_V15_PREPARED_SHA1_BITS < 0 || TC_RSA_VERIFY_V15_PREPARED_SHA1_BITS > 16 ||       \
    TC_RSA_VERIFY_V15_PREPARED_SHA224_BITS < 0 || TC_RSA_VERIFY_V15_PREPARED_SHA224_BITS > 16 ||   \
    TC_RSA_VERIFY_V15_PREPARED_SHA256_BITS < 0 || TC_RSA_VERIFY_V15_PREPARED_SHA256_BITS > 16 ||   \
    TC_RSA_VERIFY_V15_PREPARED_SHA384_BITS < 0 || TC_RSA_VERIFY_V15_PREPARED_SHA384_BITS > 16 ||   \
    TC_RSA_VERIFY_V15_PREPARED_SHA512_BITS < 0 || TC_RSA_VERIFY_V15_PREPARED_SHA512_BITS > 16
#error "Invalid RSA VERIFY_V15_PREPARED modulus mask"
#endif
#define TC_RSA_VERIFY_V15_PREPARED_FOR(hash)                                                       \
  TC_RSA_USE_BITS(TC_RSA_VERIFY_V15_PREPARED_##hash##_BITS)
#define TC_RSA_VERIFY_V15_PREPARED_MASK                                                            \
  (TC_RSA_VERIFY_V15_PREPARED_FOR(SHA1) | TC_RSA_VERIFY_V15_PREPARED_FOR(SHA224) |                 \
   TC_RSA_VERIFY_V15_PREPARED_FOR(SHA256) | TC_RSA_VERIFY_V15_PREPARED_FOR(SHA384) |               \
   TC_RSA_VERIFY_V15_PREPARED_FOR(SHA512))
#if TC_RSA_VERIFY_V15_PREPARED_MASK & ~TC_RSA_ENABLED_WIDTHS
#error "RSA VERIFY_V15_PREPARED selects a disabled modulus width"
#endif
#ifndef TC_RSA_RAW_PRIVATE_BITS
#define TC_RSA_RAW_PRIVATE_BITS 16
#endif
#if TC_RSA_RAW_PRIVATE_BITS < 0 || TC_RSA_RAW_PRIVATE_BITS > 16
#error "TC_RSA_RAW_PRIVATE_BITS must be a modulus mask or 16"
#endif
#define TC_RSA_RAW_PRIVATE_MASK TC_RSA_USE_BITS(TC_RSA_RAW_PRIVATE_BITS)
#if TC_RSA_RAW_PRIVATE_MASK & ~TC_RSA_ENABLED_WIDTHS
#error "TC_RSA_RAW_PRIVATE_BITS selects a disabled modulus width"
#endif
#ifndef TC_RSA_SIGN_V15_FULL_SHA1_BITS
#define TC_RSA_SIGN_V15_FULL_SHA1_BITS 16
#endif
#ifndef TC_RSA_SIGN_V15_FULL_SHA224_BITS
#define TC_RSA_SIGN_V15_FULL_SHA224_BITS 16
#endif
#ifndef TC_RSA_SIGN_V15_FULL_SHA256_BITS
#define TC_RSA_SIGN_V15_FULL_SHA256_BITS 16
#endif
#ifndef TC_RSA_SIGN_V15_FULL_SHA384_BITS
#define TC_RSA_SIGN_V15_FULL_SHA384_BITS 16
#endif
#ifndef TC_RSA_SIGN_V15_FULL_SHA512_BITS
#define TC_RSA_SIGN_V15_FULL_SHA512_BITS 16
#endif
#if TC_RSA_SIGN_V15_FULL_SHA1_BITS < 0 || TC_RSA_SIGN_V15_FULL_SHA1_BITS > 16 ||                   \
    TC_RSA_SIGN_V15_FULL_SHA224_BITS < 0 || TC_RSA_SIGN_V15_FULL_SHA224_BITS > 16 ||               \
    TC_RSA_SIGN_V15_FULL_SHA256_BITS < 0 || TC_RSA_SIGN_V15_FULL_SHA256_BITS > 16 ||               \
    TC_RSA_SIGN_V15_FULL_SHA384_BITS < 0 || TC_RSA_SIGN_V15_FULL_SHA384_BITS > 16 ||               \
    TC_RSA_SIGN_V15_FULL_SHA512_BITS < 0 || TC_RSA_SIGN_V15_FULL_SHA512_BITS > 16
#error "Invalid RSA v1.5 FULL signing modulus mask"
#endif
#define TC_RSA_SIGN_V15_FULL_FOR(hash) TC_RSA_USE_BITS(TC_RSA_SIGN_V15_FULL_##hash##_BITS)
#define TC_RSA_SIGN_V15_FULL_MASK                                                                  \
  (TC_RSA_SIGN_V15_FULL_FOR(SHA1) | TC_RSA_SIGN_V15_FULL_FOR(SHA224) |                             \
   TC_RSA_SIGN_V15_FULL_FOR(SHA256) | TC_RSA_SIGN_V15_FULL_FOR(SHA384) |                           \
   TC_RSA_SIGN_V15_FULL_FOR(SHA512))
#if TC_RSA_SIGN_V15_FULL_MASK & ~TC_RSA_ENABLED_WIDTHS
#error "RSA v1.5 FULL signing selects a disabled modulus width"
#endif
#ifndef TC_RSA_SIGN_V15_CRT_SHA1_BITS
#define TC_RSA_SIGN_V15_CRT_SHA1_BITS 16
#endif
#ifndef TC_RSA_SIGN_V15_CRT_SHA224_BITS
#define TC_RSA_SIGN_V15_CRT_SHA224_BITS 16
#endif
#ifndef TC_RSA_SIGN_V15_CRT_SHA256_BITS
#define TC_RSA_SIGN_V15_CRT_SHA256_BITS 16
#endif
#ifndef TC_RSA_SIGN_V15_CRT_SHA384_BITS
#define TC_RSA_SIGN_V15_CRT_SHA384_BITS 16
#endif
#ifndef TC_RSA_SIGN_V15_CRT_SHA512_BITS
#define TC_RSA_SIGN_V15_CRT_SHA512_BITS 16
#endif
#if TC_RSA_SIGN_V15_CRT_SHA1_BITS < 0 || TC_RSA_SIGN_V15_CRT_SHA1_BITS > 16 ||                     \
    TC_RSA_SIGN_V15_CRT_SHA224_BITS < 0 || TC_RSA_SIGN_V15_CRT_SHA224_BITS > 16 ||                 \
    TC_RSA_SIGN_V15_CRT_SHA256_BITS < 0 || TC_RSA_SIGN_V15_CRT_SHA256_BITS > 16 ||                 \
    TC_RSA_SIGN_V15_CRT_SHA384_BITS < 0 || TC_RSA_SIGN_V15_CRT_SHA384_BITS > 16 ||                 \
    TC_RSA_SIGN_V15_CRT_SHA512_BITS < 0 || TC_RSA_SIGN_V15_CRT_SHA512_BITS > 16
#error "Invalid RSA v1.5 CRT signing modulus mask"
#endif
#define TC_RSA_SIGN_V15_CRT_FOR(hash) TC_RSA_USE_BITS(TC_RSA_SIGN_V15_CRT_##hash##_BITS)
#define TC_RSA_SIGN_V15_CRT_MASK                                                                   \
  (TC_RSA_SIGN_V15_CRT_FOR(SHA1) | TC_RSA_SIGN_V15_CRT_FOR(SHA224) |                               \
   TC_RSA_SIGN_V15_CRT_FOR(SHA256) | TC_RSA_SIGN_V15_CRT_FOR(SHA384) |                             \
   TC_RSA_SIGN_V15_CRT_FOR(SHA512))
#if TC_RSA_SIGN_V15_CRT_MASK & ~TC_RSA_ENABLED_WIDTHS
#error "RSA v1.5 CRT signing selects a disabled modulus width"
#endif
#define TC_RSA_SIGN_V15_MASK (TC_RSA_SIGN_V15_FULL_MASK | TC_RSA_SIGN_V15_CRT_MASK)
#define TC_RSA_FULL_PRIVATE_MASK                                                                   \
  ((TC_ENABLE_RSA && TC_RSA_ENABLE_USE ? TC_RSA_ENABLED_WIDTHS : 0) | TC_RSA_RAW_PRIVATE_MASK |    \
   TC_RSA_SIGN_V15_FULL_MASK | TC_RSA_PSS_SIGN_FULL_MASK | TC_RSA_OAEP_DECRYPT_FULL_MASK)
#define TC_RSA_CRT_PRIVATE_MASK                                                                    \
  ((TC_ENABLE_RSA && TC_RSA_ENABLE_USE ? TC_RSA_ENABLED_WIDTHS : 0) | TC_RSA_SIGN_V15_CRT_MASK |   \
   TC_RSA_PSS_SIGN_CRT_MASK | TC_RSA_OAEP_DECRYPT_CRT_MASK)
#define TC_RSA_PRIVATE_EXP_MASK (TC_RSA_FULL_PRIVATE_MASK | TC_RSA_CRT_PRIVATE_MASK)
#define TC_RSA_SIGN_MASK                                                                           \
  ((TC_ENABLE_RSA && TC_RSA_ENABLE_USE ? TC_RSA_ENABLED_WIDTHS : 0) | TC_RSA_SIGN_V15_MASK |       \
   TC_RSA_PSS_SIGN_MASK)
#ifndef TC_RSA_VALIDATE_KEY_BITS
#define TC_RSA_VALIDATE_KEY_BITS 16
#endif
#if TC_RSA_VALIDATE_KEY_BITS < 0 || TC_RSA_VALIDATE_KEY_BITS > 16
#error "TC_RSA_VALIDATE_KEY_BITS must be a modulus mask or 16"
#endif
#define TC_RSA_VALIDATE_KEY_MASK TC_RSA_USE_BITS(TC_RSA_VALIDATE_KEY_BITS)
#if TC_RSA_VALIDATE_KEY_MASK & ~TC_RSA_ENABLED_WIDTHS
#error "TC_RSA_VALIDATE_KEY_BITS selects a disabled modulus width"
#endif
#ifndef TC_RSA_VALIDATE_CRT_BITS
#define TC_RSA_VALIDATE_CRT_BITS 16
#endif
#if TC_RSA_VALIDATE_CRT_BITS < 0 || TC_RSA_VALIDATE_CRT_BITS > 16
#error "TC_RSA_VALIDATE_CRT_BITS must be a modulus mask or 16"
#endif
#define TC_RSA_VALIDATE_CRT_MASK TC_RSA_USE_BITS(TC_RSA_VALIDATE_CRT_BITS)
#if TC_RSA_VALIDATE_CRT_MASK & ~TC_RSA_ENABLED_WIDTHS
#error "TC_RSA_VALIDATE_CRT_BITS selects a disabled modulus width"
#endif
#ifndef TC_RSA_DERIVE_CRT_BITS
#define TC_RSA_DERIVE_CRT_BITS 16
#endif
#if TC_RSA_DERIVE_CRT_BITS < 0 || TC_RSA_DERIVE_CRT_BITS > 16
#error "TC_RSA_DERIVE_CRT_BITS must be a modulus mask or 16"
#endif
#define TC_RSA_DERIVE_CRT_MASK TC_RSA_USE_BITS(TC_RSA_DERIVE_CRT_BITS)
#if TC_RSA_DERIVE_CRT_MASK & ~TC_RSA_ENABLED_WIDTHS
#error "TC_RSA_DERIVE_CRT_BITS selects a disabled modulus width"
#endif
#define TC_RSA_CRT_MASK (TC_RSA_VALIDATE_CRT_MASK | TC_RSA_DERIVE_CRT_MASK)
#define TC_RSA_KEY_INSPECTION_MASK (TC_RSA_VALIDATE_KEY_MASK | TC_RSA_CRT_MASK)
#define TC_RSA_PUBLIC_EXP_MASK                                                                     \
  ((TC_ENABLE_RSA && TC_RSA_ENABLE_USE ? TC_RSA_ENABLED_WIDTHS : 0) | TC_RSA_RAW_PUBLIC_MASK |     \
   TC_RSA_OAEP_ENCRYPT_MASK | TC_RSA_VERIFY_V15_MASK | TC_RSA_VERIFY_V15_PREPARED_MASK |           \
   TC_RSA_PSS_VERIFICATION_MASK)
#define TC_RSA_PREPARE_PUBLIC_MASK                                                                 \
  ((TC_ENABLE_RSA && TC_RSA_ENABLE_USE ? TC_RSA_ENABLED_WIDTHS : 0) |                              \
   TC_RSA_VERIFY_V15_PREPARED_MASK | TC_RSA_PSS_VERIFY_PREPARED_MASK)
#define TC_RSA_VERIFY_MASK                                                                         \
  ((TC_ENABLE_RSA && TC_RSA_ENABLE_USE ? TC_RSA_ENABLED_WIDTHS : 0) | TC_RSA_VERIFY_V15_MASK |     \
   TC_RSA_VERIFY_V15_PREPARED_MASK | TC_RSA_PSS_VERIFICATION_MASK)
#if TC_ENABLE_RSA && !TC_RSA_GENERATE_MASK && !TC_RSA_ENABLE_USE && !TC_RSA_PUBLIC_EXP_MASK &&     \
    !TC_RSA_ENCODE_V15_MASK && !TC_RSA_PSS_ENCODE_MASK && !TC_RSA_PRIVATE_EXP_MASK &&              \
    !TC_RSA_KEY_INSPECTION_MASK
#error "RSA requires key generation or key use"
#endif
/* RSA limb width:
 *   TC_RSA_WORD_MODE_AUTO - byte limbs with TC_RSA_SMALL or on AVR, else 32-bit
 *     (default)
 *   TC_RSA_WORD_MODE_WIDE - 64-bit limbs with a 128-bit product. Requires
 *     unsigned __int128.
 */
#define TC_RSA_WORD_MODE_AUTO 1
#define TC_RSA_WORD_MODE_WIDE 2
#ifndef TC_RSA_WORD_MODE
#define TC_RSA_WORD_MODE TC_RSA_WORD_MODE_AUTO
#endif
#if TC_RSA_WORD_MODE != TC_RSA_WORD_MODE_AUTO && TC_RSA_WORD_MODE != TC_RSA_WORD_MODE_WIDE
#error "TC_RSA_WORD_MODE must be TC_RSA_WORD_MODE_AUTO or TC_RSA_WORD_MODE_WIDE"
#endif
#if TC_RSA_WORD_MODE == TC_RSA_WORD_MODE_WIDE && (TC_RSA_SMALL || !defined(__SIZEOF_INT128__))
#error "TC_RSA_WORD_MODE_WIDE needs unsigned __int128 and excludes TC_RSA_SMALL"
#endif
/* Secret-exponent RSA exponentiation:
 *   TC_RSA_POWER_MODE_BINARY - square-and-multiply ladder, two multiplies per
 *     bit (default)
 *   TC_RSA_POWER_MODE_WINDOW - 4-bit windows over a masked table of sixteen
 *     powers
 */
#define TC_RSA_POWER_MODE_BINARY 1
#define TC_RSA_POWER_MODE_WINDOW 2
#ifndef TC_RSA_POWER_MODE
#define TC_RSA_POWER_MODE TC_RSA_POWER_MODE_BINARY
#endif
#if TC_RSA_POWER_MODE != TC_RSA_POWER_MODE_BINARY && TC_RSA_POWER_MODE != TC_RSA_POWER_MODE_WINDOW
#error "TC_RSA_POWER_MODE must be TC_RSA_POWER_MODE_BINARY or TC_RSA_POWER_MODE_WINDOW"
#endif

#endif
