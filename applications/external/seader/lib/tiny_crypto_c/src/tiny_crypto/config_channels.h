/*
 * SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
/* OSDP and GlobalPlatform secure channels.
 * Configuration: docs/configuration.md. Contracts: docs/api.md. */
#ifndef TINY_CRYPTO_CONFIG_RESOLVING
#include "config.h"
#else

#ifndef TC_ENABLE_OSDP_SC
#define TC_ENABLE_OSDP_SC TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#if TC_ENABLE_OSDP_SC != 0 && TC_ENABLE_OSDP_SC != 1
#error "TC_ENABLE_OSDP_SC must be 0 or 1"
#endif
/* OSDP selects internal AES-128 and CBC routines. Public AES modes are optional. */
#if TC_ENABLE_OSDP_SC && !TC_ENABLE_AES
#error "OSDP Secure Channel requires AES"
#endif

#ifndef TC_ENABLE_SCP
#define TC_ENABLE_SCP TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_SCP_ENABLE_01
#define TC_SCP_ENABLE_01 TC_ENABLE_SCP
#endif
#ifndef TC_SCP_ENABLE_02
#define TC_SCP_ENABLE_02 TC_ENABLE_SCP
#endif
#ifndef TC_SCP_ENABLE_03
#define TC_SCP_ENABLE_03 TC_ENABLE_SCP
#endif
#ifndef TC_SCP_ENABLE_11
#define TC_SCP_ENABLE_11 TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#ifndef TC_SCP11_ENABLE_HOST
#define TC_SCP11_ENABLE_HOST TC_SCP_ENABLE_11
#endif
#ifndef TC_SCP11_ENABLE_CARD
#define TC_SCP11_ENABLE_CARD TC_SCP_ENABLE_11
#endif
#ifndef TC_SCP11_ENABLE_A
#define TC_SCP11_ENABLE_A TC_SCP_ENABLE_11
#endif
#ifndef TC_SCP11_ENABLE_B
#define TC_SCP11_ENABLE_B TC_SCP_ENABLE_11
#endif
#ifndef TC_SCP11_ENABLE_C
#define TC_SCP11_ENABLE_C TC_SCP_ENABLE_11
#endif
#ifndef TC_SCP11_CURVES
#define TC_SCP11_CURVES 128
#endif
#ifndef TC_SCP11_AES_WIDTHS
#define TC_SCP11_AES_WIDTHS 8
#endif
#ifndef TC_SCP01_ENABLE_HOST
#define TC_SCP01_ENABLE_HOST TC_SCP_ENABLE_01
#endif
#ifndef TC_SCP01_ENABLE_CARD
#define TC_SCP01_ENABLE_CARD TC_SCP_ENABLE_01
#endif
#ifndef TC_SCP02_ENABLE_HOST
#define TC_SCP02_ENABLE_HOST TC_SCP_ENABLE_02
#endif
#ifndef TC_SCP02_ENABLE_CARD
#define TC_SCP02_ENABLE_CARD TC_SCP_ENABLE_02
#endif
#ifndef TC_SCP03_ENABLE_HOST
#define TC_SCP03_ENABLE_HOST TC_SCP_ENABLE_03
#endif
#ifndef TC_SCP03_ENABLE_CARD
#define TC_SCP03_ENABLE_CARD TC_SCP_ENABLE_03
#endif
#ifndef TC_SCP03_ENABLE_S8
#define TC_SCP03_ENABLE_S8 TC_SCP_ENABLE_03
#endif
#ifndef TC_SCP03_ENABLE_S16
#define TC_SCP03_ENABLE_S16 TC_SCP_ENABLE_03
#endif
/* Bits 0, 1 and 2 select AES-128, AES-192 and AES-256. 8 follows dynamic AES. */
#ifndef TC_SCP03_AES_WIDTHS
#define TC_SCP03_AES_WIDTHS 8
#endif
#define TC_SCP_TDEA_CORE (TC_SCP_ENABLE_01 || TC_SCP_ENABLE_02)
#if TC_ENABLE_SCP != 0 && TC_ENABLE_SCP != 1
#error "TC_ENABLE_SCP must be 0 or 1"
#endif
#if (TC_SCP_ENABLE_01 != 0 && TC_SCP_ENABLE_01 != 1) ||                                            \
    (TC_SCP_ENABLE_02 != 0 && TC_SCP_ENABLE_02 != 1) ||                                            \
    (TC_SCP_ENABLE_03 != 0 && TC_SCP_ENABLE_03 != 1) ||                                            \
    (TC_SCP_ENABLE_11 != 0 && TC_SCP_ENABLE_11 != 1)
#error "TC_SCP_ENABLE_* values must be 0 or 1"
#endif
#if (TC_SCP01_ENABLE_HOST != 0 && TC_SCP01_ENABLE_HOST != 1) ||                                    \
    (TC_SCP01_ENABLE_CARD != 0 && TC_SCP01_ENABLE_CARD != 1) ||                                    \
    (TC_SCP02_ENABLE_HOST != 0 && TC_SCP02_ENABLE_HOST != 1) ||                                    \
    (TC_SCP02_ENABLE_CARD != 0 && TC_SCP02_ENABLE_CARD != 1) ||                                    \
    (TC_SCP03_ENABLE_HOST != 0 && TC_SCP03_ENABLE_HOST != 1) ||                                    \
    (TC_SCP03_ENABLE_CARD != 0 && TC_SCP03_ENABLE_CARD != 1)
#error "SCP role selections must be 0 or 1"
#endif
#if (TC_SCP03_ENABLE_S8 != 0 && TC_SCP03_ENABLE_S8 != 1) ||                                        \
    (TC_SCP03_ENABLE_S16 != 0 && TC_SCP03_ENABLE_S16 != 1)
#error "SCP03 mode selections must be 0 or 1"
#endif
#if TC_SCP03_AES_WIDTHS < 1 || TC_SCP03_AES_WIDTHS > 8
#error "TC_SCP03_AES_WIDTHS must select AES-128, AES-192, or AES-256"
#endif
#define TC_SCP03_AES_MASK TC_AES_SELECT_WIDTHS(TC_SCP03_AES_WIDTHS, TC_AES_DYNAMIC_WIDTHS)
#if !TC_ENABLE_SCP && (TC_SCP_ENABLE_01 || TC_SCP_ENABLE_02 || TC_SCP_ENABLE_03 || TC_SCP_ENABLE_11)
#error "SCP protocol selections require TC_ENABLE_SCP"
#endif
#if TC_ENABLE_SCP && !(TC_SCP_ENABLE_01 || TC_SCP_ENABLE_02 || TC_SCP_ENABLE_03 || TC_SCP_ENABLE_11)
#error "SCP requires at least one protocol"
#endif
#if !TC_SCP_ENABLE_01 && (TC_SCP01_ENABLE_HOST || TC_SCP01_ENABLE_CARD)
#error "SCP01 roles require TC_SCP_ENABLE_01"
#endif
#if !TC_SCP_ENABLE_02 && (TC_SCP02_ENABLE_HOST || TC_SCP02_ENABLE_CARD)
#error "SCP02 roles require TC_SCP_ENABLE_02"
#endif
#if !TC_SCP_ENABLE_03 &&                                                                           \
    (TC_SCP03_ENABLE_HOST || TC_SCP03_ENABLE_CARD || TC_SCP03_ENABLE_S8 || TC_SCP03_ENABLE_S16)
#error "SCP03 roles and modes require TC_SCP_ENABLE_03"
#endif
#if TC_SCP_ENABLE_01 && !(TC_SCP01_ENABLE_HOST || TC_SCP01_ENABLE_CARD)
#error "SCP01 requires a host or card role"
#endif
#if TC_SCP_ENABLE_02 && !(TC_SCP02_ENABLE_HOST || TC_SCP02_ENABLE_CARD)
#error "SCP02 requires a host or card role"
#endif
#if TC_SCP_ENABLE_03 && !(TC_SCP03_ENABLE_HOST || TC_SCP03_ENABLE_CARD)
#error "SCP03 requires a host or card role"
#endif
#if TC_SCP_ENABLE_03 && !(TC_SCP03_ENABLE_S8 || TC_SCP03_ENABLE_S16)
#error "SCP03 requires S8 or S16"
#endif
#if TC_SCP_ENABLE_03 && (!TC_ENABLE_AES || !TC_AES_ENABLE_DYNAMIC || !TC_AES_DYNAMIC_CMAC_MASK)
#error "SCP03 requires dynamic AES-CMAC"
#endif
#if TC_SCP_ENABLE_03 && !TC_SCP03_AES_MASK
#error "SCP03 requires at least one AES key width"
#endif
#if TC_SCP_ENABLE_03 && ((TC_SCP03_AES_MASK & TC_AES_DYNAMIC_CMAC_MASK) != TC_SCP03_AES_MASK)
#error "SCP03 AES widths must be enabled for dynamic AES-CMAC"
#endif
#if TC_SCP_ENABLE_03 &&                                                                            \
    (((TC_SCP03_AES_MASK & TC_AES_DYNAMIC_BLOCK_ENCRYPT_MASK) != TC_SCP03_AES_MASK) ||             \
     ((TC_SCP03_AES_MASK & TC_AES_DYNAMIC_CBC_ENCRYPT_MASK) != TC_SCP03_AES_MASK) ||               \
     ((TC_SCP03_AES_MASK & TC_AES_DYNAMIC_CBC_DECRYPT_MASK) != TC_SCP03_AES_MASK))
#error "SCP03 AES widths require dynamic block encryption and CBC in both directions"
#endif
#if (TC_SCP11_ENABLE_HOST != 0 && TC_SCP11_ENABLE_HOST != 1) ||                                    \
    (TC_SCP11_ENABLE_CARD != 0 && TC_SCP11_ENABLE_CARD != 1)
#error "SCP11 role selections must be 0 or 1"
#endif
#if !TC_SCP_ENABLE_11 && (TC_SCP11_ENABLE_HOST || TC_SCP11_ENABLE_CARD)
#error "SCP11 roles require TC_SCP_ENABLE_11"
#endif
#if TC_SCP_ENABLE_11 && !(TC_SCP11_ENABLE_HOST || TC_SCP11_ENABLE_CARD)
#error "SCP11 requires a host or card role"
#endif
#if (TC_SCP11_ENABLE_A != 0 && TC_SCP11_ENABLE_A != 1) ||                                          \
    (TC_SCP11_ENABLE_B != 0 && TC_SCP11_ENABLE_B != 1) ||                                          \
    (TC_SCP11_ENABLE_C != 0 && TC_SCP11_ENABLE_C != 1)
#error "SCP11 variant selections must be 0 or 1"
#endif
#if !TC_SCP_ENABLE_11 && (TC_SCP11_ENABLE_A || TC_SCP11_ENABLE_B || TC_SCP11_ENABLE_C)
#error "SCP11 variants require TC_SCP_ENABLE_11"
#endif
#if TC_SCP_ENABLE_11 && !(TC_SCP11_ENABLE_A || TC_SCP11_ENABLE_B || TC_SCP11_ENABLE_C)
#error "SCP11 requires at least one variant"
#endif
#if TC_SCP11_CURVES < 0 || TC_SCP11_CURVES > 128
#error "TC_SCP11_CURVES must be a curve mask or 128"
#endif
/* SCP11 supports the NIST and Brainpool curves of at least 256 bits. */
#define TC_SCP11_AVAILABLE_CURVES (TC_EC_ECDH_MASK & ~TC_EC_CURVE_P192_BIT)
#define TC_SCP11_CURVE_MASK (TC_SCP11_CURVES == 128 ? TC_SCP11_AVAILABLE_CURVES : TC_SCP11_CURVES)
#if TC_SCP_ENABLE_11 && (!TC_SCP11_CURVE_MASK || (TC_SCP11_CURVE_MASK & ~TC_SCP11_AVAILABLE_CURVES))
#error "SCP11 requires selected ECDH curves from P-256, P-384, P-521, or Brainpool P256/P384/P512"
#endif
#if TC_SCP11_AES_WIDTHS < 1 || TC_SCP11_AES_WIDTHS > 8
#error "TC_SCP11_AES_WIDTHS must select AES-128, AES-192, or AES-256"
#endif
#define TC_SCP11_AES_MASK TC_AES_SELECT_WIDTHS(TC_SCP11_AES_WIDTHS, TC_AES_DYNAMIC_CMAC_MASK)
#if TC_SCP_ENABLE_11 &&                                                                            \
    (!TC_SCP11_AES_MASK || (TC_SCP11_AES_MASK & TC_AES_DYNAMIC_CMAC_MASK) != TC_SCP11_AES_MASK)
#error "SCP11 AES widths must be enabled for dynamic AES-CMAC"
#endif
#if TC_SCP_ENABLE_11 &&                                                                            \
    (((TC_SCP11_AES_MASK & TC_AES_DYNAMIC_BLOCK_ENCRYPT_MASK) != TC_SCP11_AES_MASK) ||             \
     ((TC_SCP11_AES_MASK & TC_AES_DYNAMIC_CBC_ENCRYPT_MASK) != TC_SCP11_AES_MASK) ||               \
     ((TC_SCP11_AES_MASK & TC_AES_DYNAMIC_CBC_DECRYPT_MASK) != TC_SCP11_AES_MASK))
#error "SCP11 AES widths require dynamic block encryption and CBC in both directions"
#endif
#if TC_SCP_ENABLE_11 && (!TC_SHA256_PUBLIC_STREAM || !TC_AES_DYNAMIC_CMAC_MASK || !TC_ENABLE_TLV)
#error "SCP11 requires SHA-256 streaming, dynamic AES-CMAC and TLV support"
#endif

#endif
