/*
 * SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
/* AES modes, widths and implementations.
 * Configuration: docs/configuration.md. Contracts: docs/api.md. */
#ifndef TINY_CRYPTO_CONFIG_RESOLVING
#include "config.h"
#else

/* AES defaults favor small constant-time firmware: one key schedule size,
 * CTR only, no authentication-mode workspaces or lookup tables. */
#ifndef TC_AES_KEY_BITS
#define TC_AES_KEY_BITS 128
#endif
#ifndef TC_AES_ENABLE_DYNAMIC
#define TC_AES_ENABLE_DYNAMIC TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_AES_DYNAMIC_WIDTHS
#define TC_AES_DYNAMIC_WIDTHS 7
#endif
#ifndef TC_AES_DYNAMIC_CBC
#define TC_AES_DYNAMIC_CBC TC_AES_ENABLE_DYNAMIC
#endif
#ifndef TC_AES_DYNAMIC_CMAC
#define TC_AES_DYNAMIC_CMAC TC_AES_ENABLE_DYNAMIC
#endif
#if (TC_AES_DYNAMIC_CBC != 0 && TC_AES_DYNAMIC_CBC != 1) ||                                        \
    (TC_AES_DYNAMIC_CMAC != 0 && TC_AES_DYNAMIC_CMAC != 1)
#error "Dynamic AES mode switches must be 0 or 1"
#endif
#if (TC_AES_DYNAMIC_CBC || TC_AES_DYNAMIC_CMAC) && !TC_AES_ENABLE_DYNAMIC
#error "Dynamic AES modes require dynamic AES keys"
#endif
#if TC_AES_DYNAMIC_WIDTHS < 1 || TC_AES_DYNAMIC_WIDTHS > 7
#error "TC_AES_DYNAMIC_WIDTHS must select at least one AES key width"
#endif
#if TC_AES_ENABLE_DYNAMIC != 0 && TC_AES_ENABLE_DYNAMIC != 1
#error "TC_AES_ENABLE_DYNAMIC must be 0 or 1"
#endif
#if TC_AES_ENABLE_DYNAMIC && !TC_ENABLE_AES
#error "Dynamic AES requires TC_ENABLE_AES"
#endif
#ifndef TC_AES_ENABLE_CBC
#define TC_AES_ENABLE_CBC TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_AES_ENABLE_CBC_ENCRYPT
#define TC_AES_ENABLE_CBC_ENCRYPT TC_AES_ENABLE_CBC
#endif
#ifndef TC_AES_ENABLE_CBC_DECRYPT
#define TC_AES_ENABLE_CBC_DECRYPT TC_AES_ENABLE_CBC
#endif
#if (TC_AES_ENABLE_CBC_ENCRYPT != 0 && TC_AES_ENABLE_CBC_ENCRYPT != 1) ||                          \
    (TC_AES_ENABLE_CBC_DECRYPT != 0 && TC_AES_ENABLE_CBC_DECRYPT != 1)
#error "AES-CBC direction selectors must be 0 or 1"
#endif
#define TC_AES_PUBLIC_CBC (TC_AES_ENABLE_CBC_ENCRYPT || TC_AES_ENABLE_CBC_DECRYPT)
#ifndef TC_AES_ENABLE_ECB
#define TC_AES_ENABLE_ECB TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_AES_ENABLE_ECB_ENCRYPT
#define TC_AES_ENABLE_ECB_ENCRYPT TC_AES_ENABLE_ECB
#endif
#ifndef TC_AES_ENABLE_ECB_DECRYPT
#define TC_AES_ENABLE_ECB_DECRYPT TC_AES_ENABLE_ECB
#endif
#if (TC_AES_ENABLE_ECB_ENCRYPT != 0 && TC_AES_ENABLE_ECB_ENCRYPT != 1) ||                          \
    (TC_AES_ENABLE_ECB_DECRYPT != 0 && TC_AES_ENABLE_ECB_DECRYPT != 1)
#error "AES-ECB direction selectors must be 0 or 1"
#endif
#define TC_AES_PUBLIC_ECB (TC_AES_ENABLE_ECB_ENCRYPT || TC_AES_ENABLE_ECB_DECRYPT)
#ifndef TC_AES_ENABLE_CTR
#define TC_AES_ENABLE_CTR TC_PROFILE_VALUE(1, 1, 1, 1)
#endif
#ifndef TC_AES_ENABLE_OFB
#define TC_AES_ENABLE_OFB TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_AES_ENABLE_GCM
#define TC_AES_ENABLE_GCM TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
/* Mode width masks use bits 0, 1 and 2 for AES-128, AES-192 and AES-256.
 * Value 8 uses the key widths from the enclosing AES configuration. */
#if TC_AES_KEY_BITS == 256
#define TC_AES_FIXED_WIDTH_MASK 4
#elif TC_AES_KEY_BITS == 192
#define TC_AES_FIXED_WIDTH_MASK 2
#else
#define TC_AES_FIXED_WIDTH_MASK 1
#endif
#define TC_AES_SELECT_WIDTHS(mask, configured)                                                     \
  (((mask) == 8) * (configured) + ((mask) != 8) * (mask))
#define TC_AES_WIDTH_ALLOWED(widths, length)                                                       \
  ((((widths) & 1) && (length) == 16) || (((widths) & 2) && (length) == 24) ||                     \
   (((widths) & 4) && (length) == 32))
#ifndef TC_AES_DYNAMIC_BLOCK_ENCRYPT_WIDTHS
#define TC_AES_DYNAMIC_BLOCK_ENCRYPT_WIDTHS 8
#endif
#if TC_AES_DYNAMIC_BLOCK_ENCRYPT_WIDTHS < 0 || TC_AES_DYNAMIC_BLOCK_ENCRYPT_WIDTHS > 8
#error "TC_AES_DYNAMIC_BLOCK_ENCRYPT_WIDTHS must select AES operation widths"
#endif
#define TC_AES_DYNAMIC_BLOCK_ENCRYPT_MASK                                                          \
  (TC_AES_ENABLE_DYNAMIC                                                                           \
       ? TC_AES_SELECT_WIDTHS(TC_AES_DYNAMIC_BLOCK_ENCRYPT_WIDTHS, TC_AES_DYNAMIC_WIDTHS)          \
       : 0)
#if (TC_AES_DYNAMIC_BLOCK_ENCRYPT_MASK & ~TC_AES_DYNAMIC_WIDTHS) != 0
#error "TC_AES_DYNAMIC_BLOCK_ENCRYPT_WIDTHS must be a subset of TC_AES_DYNAMIC_WIDTHS"
#endif
#ifndef TC_AES_DYNAMIC_BLOCK_DECRYPT_WIDTHS
#define TC_AES_DYNAMIC_BLOCK_DECRYPT_WIDTHS 8
#endif
#if TC_AES_DYNAMIC_BLOCK_DECRYPT_WIDTHS < 0 || TC_AES_DYNAMIC_BLOCK_DECRYPT_WIDTHS > 8
#error "TC_AES_DYNAMIC_BLOCK_DECRYPT_WIDTHS must select AES operation widths"
#endif
#define TC_AES_DYNAMIC_BLOCK_DECRYPT_MASK                                                          \
  (TC_AES_ENABLE_DYNAMIC                                                                           \
       ? TC_AES_SELECT_WIDTHS(TC_AES_DYNAMIC_BLOCK_DECRYPT_WIDTHS, TC_AES_DYNAMIC_WIDTHS)          \
       : 0)
#if (TC_AES_DYNAMIC_BLOCK_DECRYPT_MASK & ~TC_AES_DYNAMIC_WIDTHS) != 0
#error "TC_AES_DYNAMIC_BLOCK_DECRYPT_WIDTHS must be a subset of TC_AES_DYNAMIC_WIDTHS"
#endif
#ifndef TC_AES_DYNAMIC_CBC_ENCRYPT_WIDTHS
#define TC_AES_DYNAMIC_CBC_ENCRYPT_WIDTHS 8
#endif
#if TC_AES_DYNAMIC_CBC_ENCRYPT_WIDTHS < 0 || TC_AES_DYNAMIC_CBC_ENCRYPT_WIDTHS > 8
#error "TC_AES_DYNAMIC_CBC_ENCRYPT_WIDTHS must select AES operation widths"
#endif
#define TC_AES_DYNAMIC_CBC_ENCRYPT_MASK                                                            \
  (TC_AES_ENABLE_DYNAMIC ? TC_AES_SELECT_WIDTHS(TC_AES_DYNAMIC_CBC_ENCRYPT_WIDTHS,                 \
                                                TC_AES_DYNAMIC_CBC ? TC_AES_DYNAMIC_WIDTHS : 0)    \
                         : 0)
#if (TC_AES_DYNAMIC_CBC_ENCRYPT_MASK & ~TC_AES_DYNAMIC_WIDTHS) != 0
#error "TC_AES_DYNAMIC_CBC_ENCRYPT_WIDTHS must be a subset of TC_AES_DYNAMIC_WIDTHS"
#endif
#ifndef TC_AES_DYNAMIC_CBC_DECRYPT_WIDTHS
#define TC_AES_DYNAMIC_CBC_DECRYPT_WIDTHS 8
#endif
#if TC_AES_DYNAMIC_CBC_DECRYPT_WIDTHS < 0 || TC_AES_DYNAMIC_CBC_DECRYPT_WIDTHS > 8
#error "TC_AES_DYNAMIC_CBC_DECRYPT_WIDTHS must select AES operation widths"
#endif
#define TC_AES_DYNAMIC_CBC_DECRYPT_MASK                                                            \
  (TC_AES_ENABLE_DYNAMIC ? TC_AES_SELECT_WIDTHS(TC_AES_DYNAMIC_CBC_DECRYPT_WIDTHS,                 \
                                                TC_AES_DYNAMIC_CBC ? TC_AES_DYNAMIC_WIDTHS : 0)    \
                         : 0)
#if (TC_AES_DYNAMIC_CBC_DECRYPT_MASK & ~TC_AES_DYNAMIC_WIDTHS) != 0
#error "TC_AES_DYNAMIC_CBC_DECRYPT_WIDTHS must be a subset of TC_AES_DYNAMIC_WIDTHS"
#endif
#ifndef TC_AES_DYNAMIC_CMAC_WIDTHS
#define TC_AES_DYNAMIC_CMAC_WIDTHS 8
#endif
#if TC_AES_DYNAMIC_CMAC_WIDTHS < 0 || TC_AES_DYNAMIC_CMAC_WIDTHS > 8
#error "TC_AES_DYNAMIC_CMAC_WIDTHS must select AES operation widths"
#endif
#define TC_AES_DYNAMIC_CMAC_MASK                                                                   \
  (TC_AES_ENABLE_DYNAMIC ? TC_AES_SELECT_WIDTHS(TC_AES_DYNAMIC_CMAC_WIDTHS,                        \
                                                TC_AES_DYNAMIC_CMAC ? TC_AES_DYNAMIC_WIDTHS : 0)   \
                         : 0)
#if (TC_AES_DYNAMIC_CMAC_MASK & ~TC_AES_DYNAMIC_WIDTHS) != 0
#error "TC_AES_DYNAMIC_CMAC_WIDTHS must be a subset of TC_AES_DYNAMIC_WIDTHS"
#endif
#ifndef TC_AES_DYNAMIC_CMAC_VERIFY_WIDTHS
#define TC_AES_DYNAMIC_CMAC_VERIFY_WIDTHS 0
#endif
#if TC_AES_DYNAMIC_CMAC_VERIFY_WIDTHS < 0 || TC_AES_DYNAMIC_CMAC_VERIFY_WIDTHS > 8
#error "TC_AES_DYNAMIC_CMAC_VERIFY_WIDTHS must select AES operation widths"
#endif
#define TC_AES_DYNAMIC_CMAC_VERIFY_MASK                                                            \
  (TC_AES_ENABLE_DYNAMIC                                                                           \
       ? TC_AES_SELECT_WIDTHS(TC_AES_DYNAMIC_CMAC_VERIFY_WIDTHS, TC_AES_DYNAMIC_WIDTHS)            \
       : 0)
#if (TC_AES_DYNAMIC_CMAC_VERIFY_MASK & ~TC_AES_DYNAMIC_WIDTHS) != 0
#error "TC_AES_DYNAMIC_CMAC_VERIFY_WIDTHS must be a subset of TC_AES_DYNAMIC_WIDTHS"
#endif
#define TC_AES_DYNAMIC_KEY_MASK                                                                    \
  (TC_AES_DYNAMIC_BLOCK_ENCRYPT_MASK | TC_AES_DYNAMIC_BLOCK_DECRYPT_MASK |                         \
   TC_AES_DYNAMIC_CBC_ENCRYPT_MASK | TC_AES_DYNAMIC_CBC_DECRYPT_MASK |                             \
   TC_AES_DYNAMIC_CMAC_VERIFY_MASK)
#define TC_AES_DYNAMIC_CMAC_PROVIDER (TC_AES_DYNAMIC_CMAC_MASK || TC_PIV_SM_CORE)
#define TC_AES_MAX_SCHEDULE_BYTES(widths) (((widths) & 4) ? 240 : ((widths) & 2) ? 208 : 176)
#ifndef TC_AES_BINDING_BLOCK
#define TC_AES_BINDING_BLOCK TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#if TC_AES_BINDING_BLOCK != 0 && TC_AES_BINDING_BLOCK != 1
#error "TC_AES_BINDING_BLOCK must be 0 or 1"
#endif
#ifndef TC_AES_BLOCK_ENCRYPT_WIDTHS
#define TC_AES_BLOCK_ENCRYPT_WIDTHS 0
#endif
#ifndef TC_AES_BLOCK_DECRYPT_WIDTHS
#define TC_AES_BLOCK_DECRYPT_WIDTHS 0
#endif
#if TC_AES_BLOCK_ENCRYPT_WIDTHS < 0 || TC_AES_BLOCK_ENCRYPT_WIDTHS > 8 ||                          \
    TC_AES_BLOCK_DECRYPT_WIDTHS < 0 || TC_AES_BLOCK_DECRYPT_WIDTHS > 8
#error "Invalid AES block direction width mask"
#endif
#if TC_AES_BINDING_BLOCK
#define TC_AES_BLOCK_ENCRYPT_MASK                                                                  \
  TC_AES_SELECT_WIDTHS(TC_AES_BLOCK_ENCRYPT_WIDTHS, TC_AES_FIXED_WIDTH_MASK)
#define TC_AES_BLOCK_DECRYPT_MASK                                                                  \
  TC_AES_SELECT_WIDTHS(TC_AES_BLOCK_DECRYPT_WIDTHS, TC_AES_FIXED_WIDTH_MASK)
#if (TC_AES_BLOCK_ENCRYPT_WIDTHS | TC_AES_BLOCK_DECRYPT_WIDTHS) == 0
#error "Selected block directions require at least one AES operation and key width"
#endif
#else
#define TC_AES_BLOCK_ENCRYPT_MASK 0
#define TC_AES_BLOCK_DECRYPT_MASK 0
#endif
#define TC_AES_BINDING_BLOCK_MASK (TC_AES_BLOCK_ENCRYPT_MASK | TC_AES_BLOCK_DECRYPT_MASK)
#ifndef TC_AES_BINDING_IV_MODES
#define TC_AES_BINDING_IV_MODES TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#if TC_AES_BINDING_IV_MODES != 0 && TC_AES_BINDING_IV_MODES != 1
#error "TC_AES_BINDING_IV_MODES must be 0 or 1"
#endif
#ifndef TC_AES_CBC_ENCRYPT_WIDTHS
#define TC_AES_CBC_ENCRYPT_WIDTHS 0
#endif
#if TC_AES_CBC_ENCRYPT_WIDTHS < 0 || TC_AES_CBC_ENCRYPT_WIDTHS > 8
#error "Invalid TC_AES_CBC_ENCRYPT key-width mask"
#endif
#define TC_AES_CBC_ENCRYPT_MASK                                                                    \
  (TC_AES_BINDING_IV_MODES                                                                         \
       ? TC_AES_SELECT_WIDTHS(TC_AES_CBC_ENCRYPT_WIDTHS, TC_AES_FIXED_WIDTH_MASK)                  \
       : 0)
#ifndef TC_AES_CBC_DECRYPT_WIDTHS
#define TC_AES_CBC_DECRYPT_WIDTHS 0
#endif
#if TC_AES_CBC_DECRYPT_WIDTHS < 0 || TC_AES_CBC_DECRYPT_WIDTHS > 8
#error "Invalid TC_AES_CBC_DECRYPT key-width mask"
#endif
#define TC_AES_CBC_DECRYPT_MASK                                                                    \
  (TC_AES_BINDING_IV_MODES                                                                         \
       ? TC_AES_SELECT_WIDTHS(TC_AES_CBC_DECRYPT_WIDTHS, TC_AES_FIXED_WIDTH_MASK)                  \
       : 0)
#ifndef TC_AES_CTR_WIDTHS
#define TC_AES_CTR_WIDTHS 0
#endif
#if TC_AES_CTR_WIDTHS < 0 || TC_AES_CTR_WIDTHS > 8
#error "Invalid TC_AES_CTR key-width mask"
#endif
#define TC_AES_CTR_MASK                                                                            \
  (TC_AES_BINDING_IV_MODES ? TC_AES_SELECT_WIDTHS(TC_AES_CTR_WIDTHS, TC_AES_FIXED_WIDTH_MASK) : 0)
#ifndef TC_AES_OFB_WIDTHS
#define TC_AES_OFB_WIDTHS 0
#endif
#if TC_AES_OFB_WIDTHS < 0 || TC_AES_OFB_WIDTHS > 8
#error "Invalid TC_AES_OFB key-width mask"
#endif
#define TC_AES_OFB_MASK                                                                            \
  (TC_AES_BINDING_IV_MODES ? TC_AES_SELECT_WIDTHS(TC_AES_OFB_WIDTHS, TC_AES_FIXED_WIDTH_MASK) : 0)
#define TC_AES_IV_MODE_MASK                                                                        \
  (TC_AES_CBC_ENCRYPT_MASK | TC_AES_CBC_DECRYPT_MASK | TC_AES_CTR_MASK | TC_AES_OFB_MASK)
#if TC_AES_BINDING_IV_MODES && !TC_AES_IV_MODE_MASK
#error "Selected IV modes require at least one AES operation and key width"
#endif
#define TC_AES_BINDING_KEY_MASK (TC_AES_BINDING_BLOCK_MASK | TC_AES_IV_MODE_MASK)
#ifndef TC_AES_GCM_SEAL_WIDTHS
#define TC_AES_GCM_SEAL_WIDTHS 8
#endif
#ifndef TC_AES_GCM_OPEN_WIDTHS
#define TC_AES_GCM_OPEN_WIDTHS 8
#endif
#ifndef TC_AES_GCM_SEAL_ONESHOT_WIDTHS
#define TC_AES_GCM_SEAL_ONESHOT_WIDTHS 0
#endif
#ifndef TC_AES_GCM_SEAL_STREAM_WIDTHS
#define TC_AES_GCM_SEAL_STREAM_WIDTHS 0
#endif
#if TC_AES_GCM_SEAL_WIDTHS < 0 || TC_AES_GCM_SEAL_WIDTHS > 8 || TC_AES_GCM_OPEN_WIDTHS < 0 ||      \
    TC_AES_GCM_OPEN_WIDTHS > 8 || TC_AES_GCM_SEAL_ONESHOT_WIDTHS < 0 ||                            \
    TC_AES_GCM_SEAL_ONESHOT_WIDTHS > 8 || TC_AES_GCM_SEAL_STREAM_WIDTHS < 0 ||                     \
    TC_AES_GCM_SEAL_STREAM_WIDTHS > 8
#error "AES-GCM widths must select a key width mask or 8"
#endif
#define TC_AES_GCM_MASK(widths)                                                                    \
  (TC_AES_ENABLE_GCM * TC_AES_SELECT_WIDTHS(widths, TC_AES_FIXED_WIDTH_MASK))
#define TC_AES_GCM_SEAL_ONESHOT_MASK                                                               \
  (TC_AES_GCM_MASK(TC_AES_GCM_SEAL_WIDTHS) | TC_AES_GCM_MASK(TC_AES_GCM_SEAL_ONESHOT_WIDTHS))
#define TC_AES_GCM_SEAL_STREAM_MASK                                                                \
  (TC_AES_GCM_MASK(TC_AES_GCM_SEAL_WIDTHS) | TC_AES_GCM_MASK(TC_AES_GCM_SEAL_STREAM_WIDTHS))
#define TC_AES_GCM_SEAL_MASK (TC_AES_GCM_SEAL_ONESHOT_MASK | TC_AES_GCM_SEAL_STREAM_MASK)
#define TC_AES_GCM_OPEN_MASK TC_AES_GCM_MASK(TC_AES_GCM_OPEN_WIDTHS)
#define TC_AES_GCM_WIDTH_MASK (TC_AES_GCM_SEAL_MASK | TC_AES_GCM_OPEN_MASK)
#define TC_AES_GCM_FIXED_KEY (TC_AES_GCM_WIDTH_MASK == TC_AES_FIXED_WIDTH_MASK)
#if TC_AES_ENABLE_GCM && !TC_AES_GCM_WIDTH_MASK
#error "AES-GCM requires at least one seal or open key width"
#endif
#ifndef TC_AES_ENABLE_CCM
#define TC_AES_ENABLE_CCM TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_AES_CCM_SEAL_WIDTHS
#define TC_AES_CCM_SEAL_WIDTHS 8
#endif
#ifndef TC_AES_CCM_OPEN_WIDTHS
#define TC_AES_CCM_OPEN_WIDTHS 8
#endif
#if TC_AES_CCM_SEAL_WIDTHS < 0 || TC_AES_CCM_SEAL_WIDTHS > 8 || TC_AES_CCM_OPEN_WIDTHS < 0 ||      \
    TC_AES_CCM_OPEN_WIDTHS > 8
#error "Invalid AES-CCM key width mask"
#endif
#define TC_AES_CCM_SEAL_MASK                                                                       \
  (TC_AES_ENABLE_CCM ? TC_AES_SELECT_WIDTHS(TC_AES_CCM_SEAL_WIDTHS, TC_AES_FIXED_WIDTH_MASK) : 0)
#define TC_AES_CCM_OPEN_MASK                                                                       \
  (TC_AES_ENABLE_CCM ? TC_AES_SELECT_WIDTHS(TC_AES_CCM_OPEN_WIDTHS, TC_AES_FIXED_WIDTH_MASK) : 0)
#define TC_AES_CCM_WIDTH_MASK (TC_AES_CCM_SEAL_MASK | TC_AES_CCM_OPEN_MASK)
#if TC_AES_ENABLE_CCM && !TC_AES_CCM_WIDTH_MASK
#error "AES-CCM requires at least one seal or open key width"
#endif
#ifndef TC_AES_ENABLE_EAX
#define TC_AES_ENABLE_EAX TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_AES_EAX_SEAL_WIDTHS
#define TC_AES_EAX_SEAL_WIDTHS 8
#endif
#if TC_AES_EAX_SEAL_WIDTHS < 0 || TC_AES_EAX_SEAL_WIDTHS > 8
#error "Invalid AES-EAX seal key width mask"
#endif
#define TC_AES_EAX_SEAL_MASK                                                                       \
  (TC_AES_ENABLE_EAX ? TC_AES_SELECT_WIDTHS(TC_AES_EAX_SEAL_WIDTHS, TC_AES_FIXED_WIDTH_MASK) : 0)
#ifndef TC_AES_EAX_OPEN_WIDTHS
#define TC_AES_EAX_OPEN_WIDTHS 8
#endif
#if TC_AES_EAX_OPEN_WIDTHS < 0 || TC_AES_EAX_OPEN_WIDTHS > 8
#error "Invalid AES-EAX open key width mask"
#endif
#define TC_AES_EAX_OPEN_MASK                                                                       \
  (TC_AES_ENABLE_EAX ? TC_AES_SELECT_WIDTHS(TC_AES_EAX_OPEN_WIDTHS, TC_AES_FIXED_WIDTH_MASK) : 0)
#define TC_AES_EAX_WIDTH_MASK (TC_AES_EAX_SEAL_MASK | TC_AES_EAX_OPEN_MASK)
#if TC_AES_ENABLE_EAX && !TC_AES_EAX_WIDTH_MASK
#error "AES-EAX requires at least one seal or open key width"
#endif
#ifndef TC_AES_ENABLE_EAX_PRIME
#define TC_AES_ENABLE_EAX_PRIME TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_AES_EAX_PRIME_SEAL_WIDTHS
#define TC_AES_EAX_PRIME_SEAL_WIDTHS 8
#endif
#if TC_AES_EAX_PRIME_SEAL_WIDTHS < 0 || TC_AES_EAX_PRIME_SEAL_WIDTHS > 8
#error "Invalid AES-EAX-PRIME seal key width mask"
#endif
#define TC_AES_EAX_PRIME_SEAL_MASK                                                                 \
  (TC_AES_ENABLE_EAX_PRIME                                                                         \
       ? TC_AES_SELECT_WIDTHS(TC_AES_EAX_PRIME_SEAL_WIDTHS, TC_AES_FIXED_WIDTH_MASK)               \
       : 0)
#ifndef TC_AES_EAX_PRIME_OPEN_WIDTHS
#define TC_AES_EAX_PRIME_OPEN_WIDTHS 8
#endif
#if TC_AES_EAX_PRIME_OPEN_WIDTHS < 0 || TC_AES_EAX_PRIME_OPEN_WIDTHS > 8
#error "Invalid AES-EAX-PRIME open key width mask"
#endif
#define TC_AES_EAX_PRIME_OPEN_MASK                                                                 \
  (TC_AES_ENABLE_EAX_PRIME                                                                         \
       ? TC_AES_SELECT_WIDTHS(TC_AES_EAX_PRIME_OPEN_WIDTHS, TC_AES_FIXED_WIDTH_MASK)               \
       : 0)
#define TC_AES_EAX_PRIME_WIDTH_MASK (TC_AES_EAX_PRIME_SEAL_MASK | TC_AES_EAX_PRIME_OPEN_MASK)
#if TC_AES_ENABLE_EAX_PRIME && !TC_AES_EAX_PRIME_WIDTH_MASK
#error "AES-EAX-PRIME requires at least one seal or open key width"
#endif
#ifndef TC_AES_ENABLE_SIV
#define TC_AES_ENABLE_SIV TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_AES_SIV_SEAL_WIDTHS
#define TC_AES_SIV_SEAL_WIDTHS 8
#endif
#ifndef TC_AES_SIV_OPEN_WIDTHS
#define TC_AES_SIV_OPEN_WIDTHS 8
#endif
#if TC_AES_SIV_SEAL_WIDTHS < 0 || TC_AES_SIV_SEAL_WIDTHS > 8 || TC_AES_SIV_OPEN_WIDTHS < 0 ||      \
    TC_AES_SIV_OPEN_WIDTHS > 8
#error "Invalid AES-SIV key width mask"
#endif
#define TC_AES_SIV_SEAL_MASK                                                                       \
  (TC_AES_ENABLE_SIV ? TC_AES_SELECT_WIDTHS(TC_AES_SIV_SEAL_WIDTHS, TC_AES_FIXED_WIDTH_MASK) : 0)
#define TC_AES_SIV_OPEN_MASK                                                                       \
  (TC_AES_ENABLE_SIV ? TC_AES_SELECT_WIDTHS(TC_AES_SIV_OPEN_WIDTHS, TC_AES_FIXED_WIDTH_MASK) : 0)
#define TC_AES_SIV_WIDTH_MASK (TC_AES_SIV_SEAL_MASK | TC_AES_SIV_OPEN_MASK)
#if TC_AES_ENABLE_SIV && !TC_AES_SIV_WIDTH_MASK
#error "AES-SIV requires at least one seal or open key width"
#endif
#ifndef TC_AES_ENABLE_CMAC
#define TC_AES_ENABLE_CMAC TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_AES_CMAC_GENERATE_WIDTHS
#define TC_AES_CMAC_GENERATE_WIDTHS 8
#endif
#ifndef TC_AES_CMAC_GENERATE_ONESHOT_WIDTHS
#define TC_AES_CMAC_GENERATE_ONESHOT_WIDTHS 0
#endif
#ifndef TC_AES_CMAC_GENERATE_STREAM_WIDTHS
#define TC_AES_CMAC_GENERATE_STREAM_WIDTHS 0
#endif
#ifndef TC_AES_CMAC_VERIFY_WIDTHS
#define TC_AES_CMAC_VERIFY_WIDTHS 8
#endif
#if TC_AES_CMAC_GENERATE_WIDTHS < 0 || TC_AES_CMAC_GENERATE_WIDTHS > 8 ||                          \
    TC_AES_CMAC_GENERATE_ONESHOT_WIDTHS < 0 || TC_AES_CMAC_GENERATE_ONESHOT_WIDTHS > 8 ||          \
    TC_AES_CMAC_GENERATE_STREAM_WIDTHS < 0 || TC_AES_CMAC_GENERATE_STREAM_WIDTHS > 8 ||            \
    TC_AES_CMAC_VERIFY_WIDTHS < 0 || TC_AES_CMAC_VERIFY_WIDTHS > 8
#error "Invalid AES-CMAC key width mask"
#endif
#define TC_AES_CMAC_MASK(widths)                                                                   \
  (TC_AES_ENABLE_CMAC * TC_AES_SELECT_WIDTHS(widths, TC_AES_FIXED_WIDTH_MASK))
#define TC_AES_CMAC_GENERATE_ONESHOT_MASK                                                          \
  (TC_AES_CMAC_MASK(TC_AES_CMAC_GENERATE_WIDTHS) |                                                 \
   TC_AES_CMAC_MASK(TC_AES_CMAC_GENERATE_ONESHOT_WIDTHS))
#define TC_AES_CMAC_GENERATE_STREAM_MASK                                                           \
  (TC_AES_CMAC_MASK(TC_AES_CMAC_GENERATE_WIDTHS) |                                                 \
   TC_AES_CMAC_MASK(TC_AES_CMAC_GENERATE_STREAM_WIDTHS))
#define TC_AES_CMAC_GENERATE_MASK                                                                  \
  (TC_AES_CMAC_GENERATE_ONESHOT_MASK | TC_AES_CMAC_GENERATE_STREAM_MASK)
#define TC_AES_CMAC_VERIFY_MASK TC_AES_CMAC_MASK(TC_AES_CMAC_VERIFY_WIDTHS)
#define TC_AES_CMAC_ONESHOT_MASK (TC_AES_CMAC_GENERATE_ONESHOT_MASK | TC_AES_CMAC_VERIFY_MASK)
#define TC_AES_CMAC_WIDTH_MASK (TC_AES_CMAC_GENERATE_MASK | TC_AES_CMAC_VERIFY_MASK)
#ifndef TC_AES_CMAC_KDF_PROVIDER
#define TC_AES_CMAC_KDF_PROVIDER TC_AES_ENABLE_CMAC
#endif
#if TC_AES_CMAC_KDF_PROVIDER != 0 && TC_AES_CMAC_KDF_PROVIDER != 1
#error "TC_AES_CMAC_KDF_PROVIDER must be 0 or 1"
#endif
#ifndef TC_AES_CMAC_KDF_COUNTER_WIDTHS
#define TC_AES_CMAC_KDF_COUNTER_WIDTHS 8
#endif
#ifndef TC_AES_CMAC_KDF_FEEDBACK_WIDTHS
#define TC_AES_CMAC_KDF_FEEDBACK_WIDTHS 8
#endif
#ifndef TC_AES_CMAC_KDF_PIPELINE_WIDTHS
#define TC_AES_CMAC_KDF_PIPELINE_WIDTHS 8
#endif
#if TC_AES_CMAC_KDF_COUNTER_WIDTHS < 0 || TC_AES_CMAC_KDF_COUNTER_WIDTHS > 8 ||                    \
    TC_AES_CMAC_KDF_FEEDBACK_WIDTHS < 0 || TC_AES_CMAC_KDF_FEEDBACK_WIDTHS > 8 ||                  \
    TC_AES_CMAC_KDF_PIPELINE_WIDTHS < 0 || TC_AES_CMAC_KDF_PIPELINE_WIDTHS > 8
#error "Invalid AES-CMAC KBKDF key width mask"
#endif
#define TC_AES_CMAC_KDF_MODE_MASK(mode)                                                            \
  ((TC_ENABLE_KDF && TC_ENABLE_AES && TC_AES_ENABLE_CMAC && TC_AES_CMAC_KDF_PROVIDER)              \
       ? TC_AES_SELECT_WIDTHS(TC_AES_CMAC_KDF_##mode##_WIDTHS, TC_AES_FIXED_WIDTH_MASK)            \
       : 0)
#define TC_AES_CMAC_KDF_MASK                                                                       \
  (TC_AES_CMAC_KDF_MODE_MASK(COUNTER) | TC_AES_CMAC_KDF_MODE_MASK(FEEDBACK) |                      \
   TC_AES_CMAC_KDF_MODE_MASK(PIPELINE))
#define TC_AES_CMAC_KDF (TC_AES_CMAC_KDF_MASK != 0)
#define TC_AES_CMAC_STREAM_MASK (TC_AES_CMAC_GENERATE_STREAM_MASK | TC_AES_CMAC_KDF_MASK)
#define TC_AES_CMAC_FIXED_STREAM (TC_AES_CMAC_STREAM_MASK == TC_AES_FIXED_WIDTH_MASK)
/* SP 800-38F KW and KWP key wrap (aes_kw.c). */
#ifndef TC_AES_ENABLE_KW
#define TC_AES_ENABLE_KW TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_AES_KW_WRAP_WIDTHS
#define TC_AES_KW_WRAP_WIDTHS 8
#endif
#ifndef TC_AES_KW_UNWRAP_WIDTHS
#define TC_AES_KW_UNWRAP_WIDTHS 8
#endif
#ifndef TC_AES_KWP_WRAP_WIDTHS
#define TC_AES_KWP_WRAP_WIDTHS 8
#endif
#ifndef TC_AES_KWP_UNWRAP_WIDTHS
#define TC_AES_KWP_UNWRAP_WIDTHS 8
#endif
#define TC_AES_KW_CONFIGURED_WIDTHS                                                                \
  (TC_AES_ENABLE_DYNAMIC ? TC_AES_DYNAMIC_WIDTHS : TC_AES_FIXED_WIDTH_MASK)
#define TC_AES_KW_OPERATION_MASK(widths)                                                           \
  (TC_AES_ENABLE_KW ? TC_AES_SELECT_WIDTHS(widths, TC_AES_KW_CONFIGURED_WIDTHS) : 0)
#if TC_AES_KW_WRAP_WIDTHS < 0 || TC_AES_KW_WRAP_WIDTHS > 8
#error "Invalid AES-KW_WRAP width mask"
#endif
#define TC_AES_KW_WRAP_MASK TC_AES_KW_OPERATION_MASK(TC_AES_KW_WRAP_WIDTHS)
#if TC_AES_KW_UNWRAP_WIDTHS < 0 || TC_AES_KW_UNWRAP_WIDTHS > 8
#error "Invalid AES-KW_UNWRAP width mask"
#endif
#define TC_AES_KW_UNWRAP_MASK TC_AES_KW_OPERATION_MASK(TC_AES_KW_UNWRAP_WIDTHS)
#if TC_AES_KWP_WRAP_WIDTHS < 0 || TC_AES_KWP_WRAP_WIDTHS > 8
#error "Invalid AES-KWP_WRAP width mask"
#endif
#define TC_AES_KWP_WRAP_MASK TC_AES_KW_OPERATION_MASK(TC_AES_KWP_WRAP_WIDTHS)
#if TC_AES_KWP_UNWRAP_WIDTHS < 0 || TC_AES_KWP_UNWRAP_WIDTHS > 8
#error "Invalid AES-KWP_UNWRAP width mask"
#endif
#define TC_AES_KWP_UNWRAP_MASK TC_AES_KW_OPERATION_MASK(TC_AES_KWP_UNWRAP_WIDTHS)
#define TC_AES_KW_WIDTH_MASK                                                                       \
  (TC_AES_KW_WRAP_MASK | TC_AES_KW_UNWRAP_MASK | TC_AES_KWP_WRAP_MASK | TC_AES_KWP_UNWRAP_MASK)
#if TC_AES_ENABLE_KW && !TC_AES_KW_WIDTH_MASK
#error "AES key wrap requires at least one operation and key width"
#endif
#ifndef TC_AES_TINY
#define TC_AES_TINY TC_PROFILE_VALUE(0, 1, 0, 0)
#endif
/* Single-block AES known-answer entry points used by the CAVP harness.
 * Production builds leave them off. */
#ifndef TC_AES_CAVP
#define TC_AES_CAVP 0
#endif
#if TC_AES_CAVP != 0 && TC_AES_CAVP != 1
#error "TC_AES_CAVP must be 0 or 1"
#endif
/* GCM GHASH implementation profiles. */
#define TC_AES_GCM_GHASH_MODE_AUTO 0
#define TC_AES_GCM_GHASH_MODE_BITWISE 1
#define TC_AES_GCM_GHASH_MODE_WIDE 2
#define TC_AES_GCM_GHASH_MODE_FAST_TABLE 3
#define TC_AES_GCM_GHASH_MODE_HARDWARE 4
#ifndef TC_AES_GCM_GHASH_MODE
#define TC_AES_GCM_GHASH_MODE TC_PROFILE_VALUE(0, 1, 0, 2)
#endif
/* S-box implementations:
 *   TC_AES_SBOX_MODE_CONSTANT_TIME - algebraic inversion (default)
 *   TC_AES_SBOX_MODE_RUNTIME       - generated in RAM, then masked scan
 *   TC_AES_SBOX_MODE_FAST          - direct lookup, not constant-time
 *   TC_AES_SBOX_MODE_PACKED        - algebraic inversion, four bytes per 32-bit
 *     word
 *   TC_AES_SBOX_MODE_RUNTIME_WORDS - generated in RAM. Masked scan one word at
 *     a time.
 */
#define TC_AES_SBOX_MODE_CONSTANT_TIME 1
#define TC_AES_SBOX_MODE_RUNTIME 2
#define TC_AES_SBOX_MODE_FAST 3
#define TC_AES_SBOX_MODE_PACKED 4
#define TC_AES_SBOX_MODE_RUNTIME_WORDS 5
#ifndef TC_AES_SBOX_MODE
#define TC_AES_SBOX_MODE TC_AES_SBOX_MODE_CONSTANT_TIME
#endif
/* Both runtime modes build their tables in RAM through TC_AES_init_sbox. */
#define TC_AES_SBOX_RUNTIME_TABLES                                                                 \
  (TC_AES_SBOX_MODE == TC_AES_SBOX_MODE_RUNTIME ||                                                 \
   TC_AES_SBOX_MODE == TC_AES_SBOX_MODE_RUNTIME_WORDS)
/* 0 keeps byte-safe operations. 1 enables portable native-width helpers. */
#ifndef TC_AES_WIDE_OPS
#define TC_AES_WIDE_OPS TC_PROFILE_VALUE(0, 0, 1, 1)
#endif
#if TC_AES_ENABLE_CBC != 0 && TC_AES_ENABLE_CBC != 1
#error "TC_AES_ENABLE_CBC must be 0 or 1"
#endif
#if TC_AES_ENABLE_ECB != 0 && TC_AES_ENABLE_ECB != 1
#error "TC_AES_ENABLE_ECB must be 0 or 1"
#endif
#if TC_AES_ENABLE_CTR != 0 && TC_AES_ENABLE_CTR != 1
#error "TC_AES_ENABLE_CTR must be 0 or 1"
#endif
#if TC_AES_ENABLE_OFB != 0 && TC_AES_ENABLE_OFB != 1
#error "TC_AES_ENABLE_OFB must be 0 or 1"
#endif
#if TC_AES_ENABLE_GCM != 0 && TC_AES_ENABLE_GCM != 1
#error "TC_AES_ENABLE_GCM must be 0 or 1"
#endif
#if TC_AES_ENABLE_CCM != 0 && TC_AES_ENABLE_CCM != 1
#error "TC_AES_ENABLE_CCM must be 0 or 1"
#endif
#if TC_AES_ENABLE_EAX != 0 && TC_AES_ENABLE_EAX != 1
#error "TC_AES_ENABLE_EAX must be 0 or 1"
#endif
#if TC_AES_ENABLE_EAX_PRIME != 0 && TC_AES_ENABLE_EAX_PRIME != 1
#error "TC_AES_ENABLE_EAX_PRIME must be 0 or 1"
#endif
#if TC_AES_ENABLE_SIV != 0 && TC_AES_ENABLE_SIV != 1
#error "TC_AES_ENABLE_SIV must be 0 or 1"
#endif
#if TC_AES_ENABLE_CMAC != 0 && TC_AES_ENABLE_CMAC != 1
#error "TC_AES_ENABLE_CMAC must be 0 or 1"
#endif
#if TC_AES_ENABLE_KW != 0 && TC_AES_ENABLE_KW != 1
#error "TC_AES_ENABLE_KW must be 0 or 1"
#endif
#if TC_AES_TINY != 0 && TC_AES_TINY != 1
#error "TC_AES_TINY must be 0 or 1"
#endif
#if TC_AES_WIDE_OPS != 0 && TC_AES_WIDE_OPS != 1
#error "TC_AES_WIDE_OPS must be 0 or 1"
#endif
/* Exactly one AES key schedule size per library profile. */
#if TC_AES_KEY_BITS != 128 && TC_AES_KEY_BITS != 192 && TC_AES_KEY_BITS != 256
#error "TC_AES_KEY_BITS must be 128, 192, or 256"
#endif
#if TC_AES_GCM_GHASH_MODE < TC_AES_GCM_GHASH_MODE_AUTO ||                                          \
    TC_AES_GCM_GHASH_MODE > TC_AES_GCM_GHASH_MODE_HARDWARE
#error "TC_AES_GCM_GHASH_MODE is invalid"
#endif
/* TC_AES_TINY rejects the per-key 256-byte fast GHASH table. */
#if TC_AES_TINY && TC_AES_GCM_GHASH_MODE == TC_AES_GCM_GHASH_MODE_FAST_TABLE
#error "TC_AES_TINY forbids the 256-byte fast GHASH table"
#endif
#if TC_AES_SBOX_MODE < TC_AES_SBOX_MODE_CONSTANT_TIME ||                                           \
    TC_AES_SBOX_MODE > TC_AES_SBOX_MODE_RUNTIME_WORDS
#error                                                                                             \
    "TC_AES_SBOX_MODE must be TC_AES_SBOX_MODE_CONSTANT_TIME, _RUNTIME, _FAST, _PACKED, or _RUNTIME_WORDS"
#endif

#ifndef TC_ENABLE_TWIC_OBJECT_CRYPTO
#define TC_ENABLE_TWIC_OBJECT_CRYPTO TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#if TC_ENABLE_TWIC_OBJECT_CRYPTO != 0 && TC_ENABLE_TWIC_OBJECT_CRYPTO != 1
#error "TC_ENABLE_TWIC_OBJECT_CRYPTO must be 0 or 1"
#endif
#ifndef TC_TWIC_OBJECT_ENCRYPT
#define TC_TWIC_OBJECT_ENCRYPT TC_ENABLE_TWIC_OBJECT_CRYPTO
#endif
#ifndef TC_TWIC_OBJECT_DECRYPT
#define TC_TWIC_OBJECT_DECRYPT TC_ENABLE_TWIC_OBJECT_CRYPTO
#endif
#if (TC_TWIC_OBJECT_ENCRYPT != 0 && TC_TWIC_OBJECT_ENCRYPT != 1) ||                                \
    (TC_TWIC_OBJECT_DECRYPT != 0 && TC_TWIC_OBJECT_DECRYPT != 1)
#error "TWIC object direction switches must be 0 or 1"
#endif
#if (TC_TWIC_OBJECT_ENCRYPT || TC_TWIC_OBJECT_DECRYPT) &&                                          \
    (!TC_ENABLE_TWIC_OBJECT_CRYPTO || !TC_ENABLE_AES)
#error "TWIC object operations require TWIC object crypto and AES"
#endif

#endif
