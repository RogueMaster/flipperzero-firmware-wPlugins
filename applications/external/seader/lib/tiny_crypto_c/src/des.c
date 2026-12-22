/*
 * SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Portable DES and Triple-DES (3DES / TDES) block cipher and key schedule for
 * small embedded devices and microcontrollers. Modes live in des_modes.c.
 *
 * The compact implementation style follows kokke's tiny-AES-c:
 * https://github.com/kokke/tiny-AES-c
 *
 */

#include <string.h>
#include <tiny_crypto/des.h>
#if TC_ENABLE_DES || TC_SCP_ENABLE_01 || TC_SCP_ENABLE_02
#include "internal.h"
#include "des_internal.h"

/* AVR uses separate program and data address spaces. Plain const arrays are
 * copied into scarce SRAM at startup, so tables need both PROGMEM placement
 * and explicit reads. Other targets use normal memory accesses. */
#if defined(__AVR__) && TC_AVR_PROGMEM
#include <avr/pgmspace.h>
#define TC_DES_TABLE_STORAGE PROGMEM
#define TC_DES_READ_U32(table, index) pgm_read_dword(&(table)[(index)])
#define TC_DES_READ_U8(table, index) pgm_read_byte(&(table)[(index)])
#else
#define TC_DES_TABLE_STORAGE
#define TC_DES_READ_U32(table, index) ((table)[(index)])
#define TC_DES_READ_U8(table, index) ((table)[(index)])
#endif

/*****************************************************************************/
/* Private Lookup Tables (ROM/Flash)                                         */
/*****************************************************************************/

/* Combined S-Box & P-Permutation Tables (8 x 64 uint32_t = 2KB ROM) */
#if TC_DES_SBOX_MODE == TC_DES_SBOX_MODE_FAST
static const uint32_t SP1[64] TC_DES_TABLE_STORAGE = {
    0x00808200U, 0x00000000U, 0x00008000U, 0x00808202U, 0x00808002U, 0x00008202U, 0x00000002U,
    0x00008000U, 0x00000200U, 0x00808200U, 0x00808202U, 0x00000200U, 0x00800202U, 0x00808002U,
    0x00800000U, 0x00000002U, 0x00000202U, 0x00800200U, 0x00800200U, 0x00008200U, 0x00008200U,
    0x00808000U, 0x00808000U, 0x00800202U, 0x00008002U, 0x00800002U, 0x00800002U, 0x00008002U,
    0x00000000U, 0x00000202U, 0x00008202U, 0x00800000U, 0x00008000U, 0x00808202U, 0x00000002U,
    0x00808000U, 0x00808200U, 0x00800000U, 0x00800000U, 0x00000200U, 0x00808002U, 0x00008000U,
    0x00008200U, 0x00800002U, 0x00000200U, 0x00000002U, 0x00800202U, 0x00008202U, 0x00808202U,
    0x00008002U, 0x00808000U, 0x00800202U, 0x00800002U, 0x00000202U, 0x00008202U, 0x00808200U,
    0x00000202U, 0x00800200U, 0x00800200U, 0x00000000U, 0x00008002U, 0x00008200U, 0x00000000U,
    0x00808002U};

static const uint32_t SP2[64] TC_DES_TABLE_STORAGE = {
    0x40084010U, 0x40004000U, 0x00004000U, 0x00084010U, 0x00080000U, 0x00000010U, 0x40080010U,
    0x40004010U, 0x40000010U, 0x40084010U, 0x40084000U, 0x40000000U, 0x40004000U, 0x00080000U,
    0x00000010U, 0x40080010U, 0x00084000U, 0x00080010U, 0x40004010U, 0x00000000U, 0x40000000U,
    0x00004000U, 0x00084010U, 0x40080000U, 0x00080010U, 0x40000010U, 0x00000000U, 0x00084000U,
    0x00004010U, 0x40084000U, 0x40080000U, 0x00004010U, 0x00000000U, 0x00084010U, 0x40080010U,
    0x00080000U, 0x40004010U, 0x40080000U, 0x40084000U, 0x00004000U, 0x40080000U, 0x40004000U,
    0x00000010U, 0x40084010U, 0x00084010U, 0x00000010U, 0x00004000U, 0x40000000U, 0x00004010U,
    0x40084000U, 0x00080000U, 0x40000010U, 0x00080010U, 0x40004010U, 0x40000010U, 0x00080010U,
    0x00084000U, 0x00000000U, 0x40004000U, 0x00004010U, 0x40000000U, 0x40080010U, 0x40084010U,
    0x00084000U};

static const uint32_t SP3[64] TC_DES_TABLE_STORAGE = {
    0x00000104U, 0x04010100U, 0x00000000U, 0x04010004U, 0x04000100U, 0x00000000U, 0x00010104U,
    0x04000100U, 0x00010004U, 0x04000004U, 0x04000004U, 0x00010000U, 0x04010104U, 0x00010004U,
    0x04010000U, 0x00000104U, 0x04000000U, 0x00000004U, 0x04010100U, 0x00000100U, 0x00010100U,
    0x04010000U, 0x04010004U, 0x00010104U, 0x04000104U, 0x00010100U, 0x00010000U, 0x04000104U,
    0x00000004U, 0x04010104U, 0x00000100U, 0x04000000U, 0x04010100U, 0x04000000U, 0x00010004U,
    0x00000104U, 0x00010000U, 0x04010100U, 0x04000100U, 0x00000000U, 0x00000100U, 0x00010004U,
    0x04010104U, 0x04000100U, 0x04000004U, 0x00000100U, 0x00000000U, 0x04010004U, 0x04000104U,
    0x00010000U, 0x04000000U, 0x04010104U, 0x00000004U, 0x00010104U, 0x00010100U, 0x04000004U,
    0x04010000U, 0x04000104U, 0x00000104U, 0x04010000U, 0x00010104U, 0x00000004U, 0x04010004U,
    0x00010100U};

static const uint32_t SP4[64] TC_DES_TABLE_STORAGE = {
    0x80401000U, 0x80001040U, 0x80001040U, 0x00000040U, 0x00401040U, 0x80400040U, 0x80400000U,
    0x80001000U, 0x00000000U, 0x00401000U, 0x00401000U, 0x80401040U, 0x80000040U, 0x00000000U,
    0x00400040U, 0x80400000U, 0x80000000U, 0x00001000U, 0x00400000U, 0x80401000U, 0x00000040U,
    0x00400000U, 0x80001000U, 0x00001040U, 0x80400040U, 0x80000000U, 0x00001040U, 0x00400040U,
    0x00001000U, 0x00401040U, 0x80401040U, 0x80000040U, 0x00400040U, 0x80400000U, 0x00401000U,
    0x80401040U, 0x80000040U, 0x00000000U, 0x00000000U, 0x00401000U, 0x00001040U, 0x00400040U,
    0x80400040U, 0x80000000U, 0x80401000U, 0x80001040U, 0x80001040U, 0x00000040U, 0x80401040U,
    0x80000040U, 0x80000000U, 0x00001000U, 0x80400000U, 0x80001000U, 0x00401040U, 0x80400040U,
    0x80001000U, 0x00001040U, 0x00400000U, 0x80401000U, 0x00000040U, 0x00400000U, 0x00001000U,
    0x00401040U};

static const uint32_t SP5[64] TC_DES_TABLE_STORAGE = {
    0x00000080U, 0x01040080U, 0x01040000U, 0x21000080U, 0x00040000U, 0x00000080U, 0x20000000U,
    0x01040000U, 0x20040080U, 0x00040000U, 0x01000080U, 0x20040080U, 0x21000080U, 0x21040000U,
    0x00040080U, 0x20000000U, 0x01000000U, 0x20040000U, 0x20040000U, 0x00000000U, 0x20000080U,
    0x21040080U, 0x21040080U, 0x01000080U, 0x21040000U, 0x20000080U, 0x00000000U, 0x21000000U,
    0x01040080U, 0x01000000U, 0x21000000U, 0x00040080U, 0x00040000U, 0x21000080U, 0x00000080U,
    0x01000000U, 0x20000000U, 0x01040000U, 0x21000080U, 0x20040080U, 0x01000080U, 0x20000000U,
    0x21040000U, 0x01040080U, 0x20040080U, 0x00000080U, 0x01000000U, 0x21040000U, 0x21040080U,
    0x00040080U, 0x21000000U, 0x21040080U, 0x01040000U, 0x00000000U, 0x20040000U, 0x21000000U,
    0x00040080U, 0x01000080U, 0x20000080U, 0x00040000U, 0x00000000U, 0x20040000U, 0x01040080U,
    0x20000080U};

static const uint32_t SP6[64] TC_DES_TABLE_STORAGE = {
    0x10000008U, 0x10200000U, 0x00002000U, 0x10202008U, 0x10200000U, 0x00000008U, 0x10202008U,
    0x00200000U, 0x10002000U, 0x00202008U, 0x00200000U, 0x10000008U, 0x00200008U, 0x10002000U,
    0x10000000U, 0x00002008U, 0x00000000U, 0x00200008U, 0x10002008U, 0x00002000U, 0x00202000U,
    0x10002008U, 0x00000008U, 0x10200008U, 0x10200008U, 0x00000000U, 0x00202008U, 0x10202000U,
    0x00002008U, 0x00202000U, 0x10202000U, 0x10000000U, 0x10002000U, 0x00000008U, 0x10200008U,
    0x00202000U, 0x10202008U, 0x00200000U, 0x00002008U, 0x10000008U, 0x00200000U, 0x10002000U,
    0x10000000U, 0x00002008U, 0x10000008U, 0x10202008U, 0x00202000U, 0x10200000U, 0x00202008U,
    0x10202000U, 0x00000000U, 0x10200008U, 0x00000008U, 0x00002000U, 0x10200000U, 0x00202008U,
    0x00002000U, 0x00200008U, 0x10002008U, 0x00000000U, 0x10202000U, 0x10000000U, 0x00200008U,
    0x10002008U};

static const uint32_t SP7[64] TC_DES_TABLE_STORAGE = {
    0x00100000U, 0x02100001U, 0x02000401U, 0x00000000U, 0x00000400U, 0x02000401U, 0x00100401U,
    0x02100400U, 0x02100401U, 0x00100000U, 0x00000000U, 0x02000001U, 0x00000001U, 0x02000000U,
    0x02100001U, 0x00000401U, 0x02000400U, 0x00100401U, 0x00100001U, 0x02000400U, 0x02000001U,
    0x02100000U, 0x02100400U, 0x00100001U, 0x02100000U, 0x00000400U, 0x00000401U, 0x02100401U,
    0x00100400U, 0x00000001U, 0x02000000U, 0x00100400U, 0x02000000U, 0x00100400U, 0x00100000U,
    0x02000401U, 0x02000401U, 0x02100001U, 0x02100001U, 0x00000001U, 0x00100001U, 0x02000000U,
    0x02000400U, 0x00100000U, 0x02100400U, 0x00000401U, 0x00100401U, 0x02100400U, 0x00000401U,
    0x02000001U, 0x02100401U, 0x02100000U, 0x00100400U, 0x00000000U, 0x00000001U, 0x02100401U,
    0x00000000U, 0x00100401U, 0x02100000U, 0x00000400U, 0x02000001U, 0x02000400U, 0x00000400U,
    0x00100001U};

static const uint32_t SP8[64] TC_DES_TABLE_STORAGE = {
    0x08000820U, 0x00000800U, 0x00020000U, 0x08020820U, 0x08000000U, 0x08000820U, 0x00000020U,
    0x08000000U, 0x00020020U, 0x08020000U, 0x08020820U, 0x00020800U, 0x08020800U, 0x00020820U,
    0x00000800U, 0x00000020U, 0x08020000U, 0x08000020U, 0x08000800U, 0x00000820U, 0x00020800U,
    0x00020020U, 0x08020020U, 0x08020800U, 0x00000820U, 0x00000000U, 0x00000000U, 0x08020020U,
    0x08000020U, 0x08000800U, 0x00020820U, 0x00020000U, 0x00020820U, 0x00020000U, 0x08020800U,
    0x00000800U, 0x00000020U, 0x08020020U, 0x00000800U, 0x00020820U, 0x08000800U, 0x00000020U,
    0x08000020U, 0x08020000U, 0x08020020U, 0x08000000U, 0x00020000U, 0x08000820U, 0x00000000U,
    0x08020820U, 0x00020020U, 0x08000020U, 0x08020000U, 0x08000800U, 0x08000820U, 0x00000000U,
    0x08020820U, 0x00020800U, 0x00020800U, 0x00000820U, 0x00000820U, 0x00020020U, 0x08000000U,
    0x08020800U};
#else
/* Algebraic normal form for the eight S-boxes after the P permutation.
 * Each word evaluates one monomial for all 32 output bits in parallel. */
static const uint32_t des_sbox_output_masks[8] TC_DES_TABLE_STORAGE = {
    0x00808202U, 0x40084010U, 0x04010104U, 0x80401040U,
    0x21040080U, 0x10202008U, 0x02100401U, 0x08020820U};

static const uint32_t des_sbox_anf[64] TC_DES_TABLE_STORAGE = {
    0xd8d8dbbcU, 0x0fed827dU, 0x5bde2ffdU, 0xb1409cc2U, 0xc4344efeU, 0x994199c4U, 0xb74b9f80U,
    0x18a17754U, 0xaacffd09U, 0x310456d4U, 0x6423d3eeU, 0x30048804U, 0x5b802384U, 0x7984ae84U,
    0x73c0208dU, 0xb154ad95U, 0x57d29dbeU, 0xa85bd242U, 0xa80102e6U, 0xe86318c4U, 0x291da33dU,
    0x6b038292U, 0x8928cde6U, 0xe2527748U, 0x92b93275U, 0xc14f8a07U, 0x202143c0U, 0x010151c2U,
    0x08c13385U, 0x984636c5U, 0x00000000U, 0x00000000U, 0xce9f72dcU, 0xbc70ed87U, 0x15e29e03U,
    0xd94e56e3U, 0x20d201e7U, 0x97c21166U, 0x6c4ea18eU, 0x9a6f690dU, 0xf530cdaaU, 0xb9604089U,
    0xdce27ca7U, 0x1128dd6cU, 0x4880a3e2U, 0x6a803ce6U, 0x61d420cbU, 0xa241b7c7U, 0xe471c301U,
    0x640da284U, 0xe443c0e6U, 0x27895a46U, 0xe1c11fe5U, 0x5b946a04U, 0xa1e81f7bU, 0x593aa394U,
    0xe4ad8fabU, 0xbf5de609U, 0x64438e59U, 0xf8e3dedaU, 0xe9d593e7U, 0x1c848eafU, 0x00000000U,
    0x00000000U};
#endif

/* Permuted Choice 1 (PC-1) matrices */
static const uint8_t PC1_C[28] TC_DES_TABLE_STORAGE = {57, 49, 41, 33, 25, 17, 9,  1,  58, 50,
                                                       42, 34, 26, 18, 10, 2,  59, 51, 43, 35,
                                                       27, 19, 11, 3,  60, 52, 44, 36};

static const uint8_t PC1_D[28] TC_DES_TABLE_STORAGE = {63, 55, 47, 39, 31, 23, 15, 7,  62, 54,
                                                       46, 38, 30, 22, 14, 6,  61, 53, 45, 37,
                                                       29, 21, 13, 5,  28, 20, 12, 4};

/* Permuted Choice 2 (PC-2) matrix */
/* DES_ prefix avoids AVR register macros such as PC2. */
static const uint8_t DES_PC2[48] TC_DES_TABLE_STORAGE = {
    14, 17, 11, 24, 1,  5,  3,  28, 15, 6,  21, 10, 23, 19, 12, 4,  26, 8,  16, 7,  27, 20, 13, 2,
    41, 52, 31, 37, 47, 55, 30, 40, 51, 45, 33, 48, 44, 49, 39, 56, 34, 53, 46, 42, 50, 36, 29, 32};

/* Subkey Left Shift Schedule */
static const uint8_t SHIFTS[16] TC_DES_TABLE_STORAGE = {1, 1, 2, 2, 2, 2, 2, 2,
                                                        1, 2, 2, 2, 2, 2, 2, 1};

/*****************************************************************************/
/* Private Helper Functions                                                  */
/*****************************************************************************/

/* 1 when the byte is zero, otherwise 0, without a data-dependent branch. */
static uint8_t tc_des_is_zero(uint8_t value)
{
  return (uint8_t)(((uint16_t)(value - 1u) >> 8) & 1u);
}

int tc_des_keys_equal(const uint8_t* left, const uint8_t* right)
{
  uint8_t diff = 0;
  size_t i;

  for (i = 0; i < TC_DES_KEYLEN; ++i)
    diff |= (uint8_t)((left[i] ^ right[i]) & 0xfeu);
  return tc_des_is_zero(diff);
}

#if TC_DES_REJECT_WEAK_KEYS
/* The four weak and twelve semi-weak DES keys. Parity bits are ignored when
 * comparing, so equivalent encodings are rejected too. */
static const uint8_t des_weak_keys[16][TC_DES_KEYLEN] TC_DES_TABLE_STORAGE = {
    {0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01},
    {0xfe, 0xfe, 0xfe, 0xfe, 0xfe, 0xfe, 0xfe, 0xfe},
    {0xe0, 0xe0, 0xe0, 0xe0, 0xf1, 0xf1, 0xf1, 0xf1},
    {0x1f, 0x1f, 0x1f, 0x1f, 0x0e, 0x0e, 0x0e, 0x0e},
    {0x01, 0xfe, 0x01, 0xfe, 0x01, 0xfe, 0x01, 0xfe},
    {0xfe, 0x01, 0xfe, 0x01, 0xfe, 0x01, 0xfe, 0x01},
    {0x1f, 0xe0, 0x1f, 0xe0, 0x0e, 0xf1, 0x0e, 0xf1},
    {0xe0, 0x1f, 0xe0, 0x1f, 0xf1, 0x0e, 0xf1, 0x0e},
    {0x01, 0xe0, 0x01, 0xe0, 0x01, 0xf1, 0x01, 0xf1},
    {0xe0, 0x01, 0xe0, 0x01, 0xf1, 0x01, 0xf1, 0x01},
    {0x1f, 0xfe, 0x1f, 0xfe, 0x0e, 0xfe, 0x0e, 0xfe},
    {0xfe, 0x1f, 0xfe, 0x1f, 0xfe, 0x0e, 0xfe, 0x0e},
    {0x01, 0x1f, 0x01, 0x1f, 0x01, 0x0e, 0x01, 0x0e},
    {0x1f, 0x01, 0x1f, 0x01, 0x0e, 0x01, 0x0e, 0x01},
    {0xe0, 0xfe, 0xe0, 0xfe, 0xf1, 0xfe, 0xf1, 0xfe},
    {0xfe, 0xe0, 0xfe, 0xe0, 0xfe, 0xf1, 0xfe, 0xf1}};

static int tc_des_key_is_weak(const uint8_t* key)
{
  uint8_t weak = 0;
  size_t candidate;
  size_t i;

  for (candidate = 0; candidate < 16; ++candidate) {
    uint8_t diff = 0;
    for (i = 0; i < TC_DES_KEYLEN; ++i)
      diff |= (uint8_t)((key[i] ^ TC_DES_READ_U8(des_weak_keys[candidate], i)) & 0xfeu);
    weak |= tc_des_is_zero(diff);
  }
  return weak;
}

/* Every applicable check runs, and only the public key length selects
 * which ones apply. */
int tc_des_bundle_is_rejected(const uint8_t* key, size_t keylen)
{
  uint8_t rejected = (uint8_t)tc_des_key_is_weak(key);
  if (keylen >= TC_DES_KEYLEN_2KEY) {
    rejected |= (uint8_t)tc_des_key_is_weak(key + TC_DES_KEYLEN);
    rejected |= (uint8_t)tc_des_keys_equal(key, key + TC_DES_KEYLEN);
  }
  if (keylen == TC_DES_KEYLEN_3KEY) {
    rejected |= (uint8_t)tc_des_key_is_weak(key + (2u * TC_DES_KEYLEN));
    rejected |= (uint8_t)tc_des_keys_equal(key + TC_DES_KEYLEN, key + (2u * TC_DES_KEYLEN));
  }
  return rejected;
}
#endif

static inline uint8_t tc_des_get_key_bit(const uint8_t* key, uint8_t bit_1based)
{
  uint8_t byte_idx = (uint8_t)((bit_1based - 1) / 8);
  uint8_t bit_idx = (uint8_t)(7 - ((bit_1based - 1) % 8));
  return (key[byte_idx] >> bit_idx) & 1U;
}

void tc_des_key_schedule(TC_DES_round_key* sk, const uint8_t* key)
{
  uint32_t C = 0;
  uint32_t D = 0;

  for (uint8_t i = 0; i < 28; ++i) {
    C = (C << 1) | tc_des_get_key_bit(key, TC_DES_READ_U8(PC1_C, i));
    D = (D << 1) | tc_des_get_key_bit(key, TC_DES_READ_U8(PC1_D, i));
  }

  for (uint8_t r = 0; r < 16; ++r) {
    uint8_t shift = TC_DES_READ_U8(SHIFTS, r);
    C = ((C << shift) | (C >> (28 - shift))) & 0x0FFFFFFFU;
    D = ((D << shift) | (D >> (28 - shift))) & 0x0FFFFFFFU;

    memset(sk[r], 0, sizeof(sk[r]));

    for (uint8_t i = 0; i < 48; ++i) {
      uint8_t bit_pos = TC_DES_READ_U8(DES_PC2, i);
      uint8_t bit_val;
      if (bit_pos <= 28)
        bit_val = (uint8_t)((C >> (28u - bit_pos)) & 1u);
      else
        bit_val = (uint8_t)((D >> (56u - bit_pos)) & 1u);
#if TC_DES_SBOX_MODE == TC_DES_SBOX_MODE_FAST
      uint8_t group = (uint8_t)(i / 6u);
      uint8_t word = (uint8_t)((group & 1u) == 0u);
      uint8_t byte = (uint8_t)(3u - (group / 2u));
      uint8_t shift_in_word = (uint8_t)(byte * 8u + 5u - (i % 6u));
      sk[r][word] |= (uint32_t)bit_val << shift_in_word;
#else
      sk[r][i / 8u] |= (uint8_t)(bit_val << (7u - (i % 8u)));
#endif
    }
  }
  TC_secure_zero(&C, sizeof C);
  TC_secure_zero(&D, sizeof D);
}

/* A single key fills sk[0..15]. A TDEA bundle fills sk[0..47] with K1, K2
 * and K3, where two-key TDEA repeats K1 as K3. */
void tc_des_schedule_key(TC_DES_round_key* sk, const uint8_t* key, size_t keylen)
{
  tc_des_key_schedule(&sk[0], key);
#if TC_DES_TDEA_PRIMITIVE
  if (keylen == TC_DES_KEYLEN)
    return;
  tc_des_key_schedule(&sk[16], key + TC_DES_KEYLEN);
  if (keylen == TC_DES_KEYLEN_2KEY)
    memcpy(&sk[32], &sk[0], 16u * sizeof(sk[0]));
  else
    tc_des_key_schedule(&sk[32], key + TC_DES_KEYLEN_2KEY);
#else
  (void)keylen;
#endif
}

/* Fast 32-bit Outerbridge Initial Permutation (IP) */
static inline void tc_des_initial_permutation(uint32_t* pL, uint32_t* pR)
{
  uint32_t L = *pL;
  uint32_t R = *pR;
  uint32_t t;

  t = ((L >> 4) ^ R) & 0x0F0F0F0FU;
  R ^= t;
  L ^= (t << 4);

  t = ((L >> 16) ^ R) & 0x0000FFFFU;
  R ^= t;
  L ^= (t << 16);

  t = ((R >> 2) ^ L) & 0x33333333U;
  L ^= t;
  R ^= (t << 2);

  t = ((R >> 8) ^ L) & 0x00FF00FFU;
  L ^= t;
  R ^= (t << 8);

  t = ((L >> 1) ^ R) & 0x55555555U;
  R ^= t;
  L ^= (t << 1);

  *pL = L;
  *pR = R;
}

/* Fast 32-bit Outerbridge Final Permutation (FP = IP^-1) */
static inline void tc_des_final_permutation(uint32_t* pL, uint32_t* pR)
{
  uint32_t L = *pL;
  uint32_t R = *pR;
  uint32_t t;

  t = ((R >> 1) ^ L) & 0x55555555U;
  L ^= t;
  R ^= (t << 1);

  t = ((L >> 8) ^ R) & 0x00FF00FFU;
  R ^= t;
  L ^= (t << 8);

  t = ((L >> 2) ^ R) & 0x33333333U;
  R ^= t;
  L ^= (t << 2);

  t = ((R >> 16) ^ L) & 0x0000FFFFU;
  L ^= t;
  R ^= (t << 16);

  t = ((R >> 4) ^ L) & 0x0F0F0F0FU;
  L ^= t;
  R ^= (t << 4);

  *pL = L;
  *pR = R;
}

#if TC_DES_SBOX_MODE == TC_DES_SBOX_MODE_CONSTANT_TIME
static uint32_t tc_des_input_plane(const uint8_t inputs[8], uint8_t bit)
{
  uint32_t plane = 0;

  for (uint8_t box = 0; box < 8; ++box) {
    uint32_t selected = 0u - (uint32_t)((inputs[box] >> bit) & 1u);
    plane |= selected & TC_DES_READ_U32(des_sbox_output_masks, box);
  }
  return plane;
}

#if TC_RESOURCE_PROFILE != TC_RESOURCE_MICRO && !defined(__AVR__)
static uint32_t tc_des_round(const uint8_t inputs[8], uint32_t variables[6], uint32_t low[8],
                             uint32_t high[8])
{
  uint32_t result = TC_DES_READ_U32(des_sbox_anf, 0);

  for (uint8_t bit = 0; bit < 6; ++bit)
    variables[bit] = tc_des_input_plane(inputs, bit);

  /* Split the 6-bit monomial index into low (bits 0..2) and high (bits 3..5)
   * products so each of the 63 nonempty monomials takes one AND with zero
   * branches. All arrays are wiped once at the end of tc_des_cipher_block. */
  low[0] = UINT32_MAX;
  low[1] = variables[0];
  low[2] = variables[1];
  low[3] = variables[0] & variables[1];
  low[4] = variables[2];
  low[5] = variables[0] & variables[2];
  low[6] = variables[1] & variables[2];
  low[7] = low[3] & variables[2];

  high[0] = UINT32_MAX;
  high[1] = variables[3];
  high[2] = variables[4];
  high[3] = variables[3] & variables[4];
  high[4] = variables[5];
  high[5] = variables[3] & variables[5];
  high[6] = variables[4] & variables[5];
  high[7] = high[3] & variables[5];

  for (uint8_t monomial = 1; monomial < 64; ++monomial)
    result ^= (low[monomial & 7u] & high[monomial >> 3]) & TC_DES_READ_U32(des_sbox_anf, monomial);
  return result;
}
#else
static uint32_t tc_des_round(const uint8_t inputs[8], uint32_t variables[6])
{
  uint32_t result = TC_DES_READ_U32(des_sbox_anf, 0);

  for (uint8_t bit = 0; bit < 6; ++bit)
    variables[bit] = tc_des_input_plane(inputs, bit);

  for (uint8_t monomial = 1; monomial < 64; ++monomial) {
    uint32_t term = UINT32_MAX;
    for (uint8_t bit = 0; bit < 6; ++bit) {
      if ((monomial & (1u << bit)) != 0)
        term &= variables[bit];
    }
    result ^= term & TC_DES_READ_U32(des_sbox_anf, monomial);
  }
  return result;
}
#endif
#endif

/* Single DES block cipher core. Every key-dependent temporary is wiped once
 * before return. L and R end as the output block and need no wipe. */
void tc_des_cipher_block(const TC_DES_round_key* sk, uint8_t* buf, int decrypt)
{
  uint32_t L = tc_internal_load_be32(buf);
  uint32_t R = tc_internal_load_be32(buf + 4);
  uint32_t f_res = 0;
#if TC_DES_SBOX_MODE == TC_DES_SBOX_MODE_FAST
  uint32_t t = 0;
#else
  uint8_t sk8[8];
  uint8_t b[8];
  uint32_t variables[6];
#if TC_RESOURCE_PROFILE != TC_RESOURCE_MICRO && !defined(__AVR__)
  uint32_t low[8];
  uint32_t high[8];
#endif
#endif

  tc_des_initial_permutation(&L, &R);

  for (int i = 0; i < 16; ++i) {
    int r = decrypt ? (15 - i) : i;

#if TC_DES_SBOX_MODE == TC_DES_SBOX_MODE_FAST
    t = ((R << 1) | (R >> 31)) ^ sk[r][0];
    f_res = TC_DES_READ_U32(SP8, t & 0x3fu) ^ TC_DES_READ_U32(SP6, (t >> 8) & 0x3fu) ^
            TC_DES_READ_U32(SP4, (t >> 16) & 0x3fu) ^ TC_DES_READ_U32(SP2, (t >> 24) & 0x3fu);
    t = ((R >> 3) | (R << 29)) ^ sk[r][1];
    f_res ^= TC_DES_READ_U32(SP7, t & 0x3fu) ^ TC_DES_READ_U32(SP5, (t >> 8) & 0x3fu) ^
             TC_DES_READ_U32(SP3, (t >> 16) & 0x3fu) ^ TC_DES_READ_U32(SP1, (t >> 24) & 0x3fu);
#else
    /* Split the packed 48 bits at 6-bit boundaries without 64-bit arithmetic. */
    const uint8_t* packed = sk[r];
    sk8[0] = (uint8_t)(packed[0] >> 2);
    sk8[1] = (uint8_t)(((packed[0] & 0x03u) << 4) | (packed[1] >> 4));
    sk8[2] = (uint8_t)(((packed[1] & 0x0fu) << 2) | (packed[2] >> 6));
    sk8[3] = (uint8_t)(packed[2] & 0x3fu);
    sk8[4] = (uint8_t)(packed[3] >> 2);
    sk8[5] = (uint8_t)(((packed[3] & 0x03u) << 4) | (packed[4] >> 4));
    sk8[6] = (uint8_t)(((packed[4] & 0x0fu) << 2) | (packed[5] >> 6));
    sk8[7] = (uint8_t)(packed[5] & 0x3fu);

    b[0] = (uint8_t)((((R & 1U) << 5) | ((R >> 27) & 0x1FU)) ^ sk8[0]);
    b[1] = (uint8_t)(((R >> 23) & 0x3FU) ^ sk8[1]);
    b[2] = (uint8_t)(((R >> 19) & 0x3FU) ^ sk8[2]);
    b[3] = (uint8_t)(((R >> 15) & 0x3FU) ^ sk8[3]);
    b[4] = (uint8_t)(((R >> 11) & 0x3FU) ^ sk8[4]);
    b[5] = (uint8_t)(((R >> 7) & 0x3FU) ^ sk8[5]);
    b[6] = (uint8_t)(((R >> 3) & 0x3FU) ^ sk8[6]);
    b[7] = (uint8_t)((((R & 0x1FU) << 1) | ((R >> 31) & 1U)) ^ sk8[7]);

#if TC_RESOURCE_PROFILE != TC_RESOURCE_MICRO && !defined(__AVR__)
    f_res = tc_des_round(b, variables, low, high);
#else
    f_res = tc_des_round(b, variables);
#endif
#endif

    f_res ^= L;
    L = R;
    R = f_res;
  }

  tc_des_final_permutation(&L, &R);

  tc_internal_store_be32(buf, R);
  tc_internal_store_be32(buf + 4, L);

  TC_secure_zero(&f_res, sizeof f_res);
#if TC_DES_SBOX_MODE == TC_DES_SBOX_MODE_FAST
  TC_secure_zero(&t, sizeof t);
#else
  TC_secure_zero(sk8, sizeof sk8);
  TC_secure_zero(b, sizeof b);
  TC_secure_zero(variables, sizeof variables);
#if TC_RESOURCE_PROFILE != TC_RESOURCE_MICRO && !defined(__AVR__)
  TC_secure_zero(low, sizeof low);
  TC_secure_zero(high, sizeof high);
#endif
#endif
}

#if TC_DES_NEED_FORWARD
/* Run one DES stage or the EDE bundle selected by the key length. */
void tc_des_encrypt_scheduled(const void* schedule, uint8_t block[TC_DES_BLOCKLEN], int triple)
{
  const TC_DES_round_key* sk = (const TC_DES_round_key*)schedule;
  tc_des_cipher_block(&sk[0], block, 0);
#if TC_DES_TDEA_PRIMITIVE
  if (triple) {
    tc_des_cipher_block(&sk[16], block, 1);
    tc_des_cipher_block(&sk[32], block, 0);
  }
#else
  (void)triple;
#endif
}

#endif

#if TC_DES_NEED_INVERSE
void tc_des_decrypt_scheduled(const void* schedule, uint8_t block[TC_DES_BLOCKLEN], int triple)
{
  const TC_DES_round_key* sk = (const TC_DES_round_key*)schedule;
#if TC_DES_TDEA_PRIMITIVE
  if (triple) {
    tc_des_cipher_block(&sk[32], block, 1);
    tc_des_cipher_block(&sk[16], block, 0);
  }
#else
  (void)triple;
#endif
  tc_des_cipher_block(&sk[0], block, 1);
}
#endif
#endif
