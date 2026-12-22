/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * GHASH for AES-GCM (NIST SP 800-38D section 6.4). Multiplication in
 * GF(2^128) uses the bit-reflected GCM convention and the reduction constant
 * R = 0xe1 || 0^120.
 *
 * TC_AES_GCM_GHASH_MODE selects one multiplier at build time:
 * - BITWISE: constant-time byte loop with the smallest code and no table.
 * - WIDE: constant-time 64-bit shift loop when uint64_t is available.
 * - FAST_TABLE: 16-entry nibble table in the context (256 bytes of RAM),
 *   rebuilt for each key. Each lookup index is a nibble of the running
 *   accumulator, which depends on H, so lookup timing depends on the key.
 *   Use it only where cache timing is unobservable.
 * - HARDWARE: TC_AES_GCM_hardware_multiply supplied by the platform.
 * - AUTO: WIDE when TC_AES_WIDE_OPS is set, otherwise BITWISE. */
#include "aes_internal.h"
#include "aes_ghash_internal.h"

#if TC_AES_ENABLE_GCM

#if TC_AES_GCM_GHASH_EFFECTIVE_MODE == TC_AES_GCM_GHASH_MODE_BITWISE ||                            \
    TC_AES_GCM_GHASH_EFFECTIVE_MODE == TC_AES_GCM_GHASH_MODE_FAST_TABLE
static void tc_aes_gcm_multiply_x(uint8_t value[TC_AES_BLOCKLEN])
{
  uint8_t carry = 0;
  unsigned i;

  for (i = 0; i < TC_AES_BLOCKLEN; ++i) {
    const uint8_t next_carry = (uint8_t)(value[i] & 1u);
    value[i] = (uint8_t)((value[i] >> 1) | (carry << 7));
    carry = next_carry;
  }
  value[0] ^= (uint8_t)(0xe1u & (uint8_t)(0u - carry));
}
#endif

#if TC_AES_GCM_GHASH_EFFECTIVE_MODE == TC_AES_GCM_GHASH_MODE_BITWISE
/* Constant-time bytewise multiplication in GF(2^128). */
static void tc_aes_gcm_multiply_bitwise(uint8_t* result, const uint8_t* left, const uint8_t* right)
{
  uint8_t z[TC_AES_BLOCKLEN] = {0};
  uint8_t v[TC_AES_BLOCKLEN];
  unsigned bit;

  memcpy(v, right, TC_AES_BLOCKLEN);
  for (bit = 0; bit < 128; ++bit) {
    const uint8_t bit_mask = (uint8_t)(0u - (uint8_t)((left[bit / 8u] >> (7u - (bit % 8u))) & 1u));
    unsigned i;

    for (i = 0; i < TC_AES_BLOCKLEN; ++i)
      z[i] ^= (uint8_t)(v[i] & bit_mask);

    tc_aes_gcm_multiply_x(v);
  }
  memcpy(result, z, TC_AES_BLOCKLEN);
  TC_secure_zero(z, sizeof(z));
  TC_secure_zero(v, sizeof(v));
}
#endif

#if TC_AES_GCM_GHASH_EFFECTIVE_MODE == TC_AES_GCM_GHASH_MODE_WIDE
static void tc_aes_gcm_multiply_wide(uint8_t* result, const uint8_t* left, const uint8_t* right)
{
  uint64_t xh = tc_internal_load_be64(left);
  uint64_t xl = tc_internal_load_be64(left + 8);
  uint64_t zh = 0;
  uint64_t zl = 0;
  uint64_t vh = tc_internal_load_be64(right);
  uint64_t vl = tc_internal_load_be64(right + 8);
  unsigned bit;

  for (bit = 0; bit < 128; ++bit) {
    const uint64_t bit_mask = 0u - (xh >> 63);
    const uint64_t reduction = 0xe100000000000000ULL & (0u - (vl & 1u));
    zh ^= vh & bit_mask;
    zl ^= vl & bit_mask;
    vl = (vl >> 1) | (vh << 63);
    vh = (vh >> 1) ^ reduction;
    xh = (xh << 1) | (xl >> 63);
    xl <<= 1;
  }
  tc_internal_store_be64(result, zh);
  tc_internal_store_be64(result + 8, zl);
}
#endif

#if TC_AES_GCM_GHASH_EFFECTIVE_MODE == TC_AES_GCM_GHASH_MODE_FAST_TABLE
/* Shoup 4-bit reduction table for GF(2^128) with R = 0xe1 || 0^120. */
static const uint16_t tc_aes_gcm_reduce4[16] = {
    0x0000u, 0x1c20u, 0x3840u, 0x2460u, 0x7080u, 0x6ca0u, 0x48c0u, 0x54e0u,
    0xe100u, 0xfd20u, 0xd940u, 0xc560u, 0x9180u, 0x8da0u, 0xa9c0u, 0xb5e0u};

void tc_aes_gcm_init_table(struct TC_AES_GCM_ctx* ctx)
{
  memset(ctx->ghash_table[0], 0, TC_AES_BLOCKLEN);
  /* Bit-reflected basis: 8 -> H, 4 -> x*H, 2 -> x^2*H, 1 -> x^3*H. */
  memcpy(ctx->ghash_table[8], ctx->h, TC_AES_BLOCKLEN);
  for (unsigned bit = 4; bit > 0; bit >>= 1) {
    memcpy(ctx->ghash_table[bit], ctx->ghash_table[bit << 1], TC_AES_BLOCKLEN);
    tc_aes_gcm_multiply_x(ctx->ghash_table[bit]);
  }
  for (unsigned step = 2; step <= 8; step <<= 1) {
    for (unsigned j = 1; j < step; ++j) {
      memcpy(ctx->ghash_table[step | j], ctx->ghash_table[step], TC_AES_BLOCKLEN);
      tc_internal_xor(ctx->ghash_table[step | j], ctx->ghash_table[j], TC_AES_BLOCKLEN);
    }
  }
}

static void tc_aes_gcm_multiply_fast_table(uint8_t* result, const uint8_t* left,
                                           const struct TC_AES_GCM_ctx* ctx)
{
  uint8_t value[TC_AES_BLOCKLEN] = {0};
  uint8_t position = 32;

  /* Horner evaluation from least-significant to most-significant nibble. */
  while (position > 0) {
    const uint8_t nibble_position = (uint8_t)(--position);
    const uint8_t nibble =
        (uint8_t)((nibble_position & 1u) == 0u ? left[nibble_position / 2u] >> 4
                                               : left[nibble_position / 2u] & 0x0fu);
    const uint16_t reduction = tc_aes_gcm_reduce4[value[TC_AES_BLOCKLEN - 1] & 0x0fu];
    for (unsigned i = TC_AES_BLOCKLEN - 1; i > 0; --i)
      value[i] = (uint8_t)((value[i] >> 4) | (value[i - 1] << 4));
    value[0] = (uint8_t)((value[0] >> 4) ^ (uint8_t)(reduction >> 8));
    value[1] ^= (uint8_t)reduction;
    tc_internal_xor(value, ctx->ghash_table[nibble], TC_AES_BLOCKLEN);
  }
  memcpy(result, value, TC_AES_BLOCKLEN);
  TC_secure_zero(value, sizeof(value));
}
#endif

/* result = left * H. The built-in multipliers read left in full before they
 * write result, so result may alias left. The hardware contract requires
 * distinct arrays. */
static void tc_aes_gcm_multiply(uint8_t* result, const uint8_t* left,
                                const struct TC_AES_GCM_ctx* ctx)
{
#if TC_AES_GCM_GHASH_EFFECTIVE_MODE == TC_AES_GCM_GHASH_MODE_HARDWARE
  TC_AES_GCM_hardware_multiply(result, left, ctx->h);
#elif TC_AES_GCM_GHASH_EFFECTIVE_MODE == TC_AES_GCM_GHASH_MODE_FAST_TABLE
  tc_aes_gcm_multiply_fast_table(result, left, ctx);
#elif TC_AES_GCM_GHASH_EFFECTIVE_MODE == TC_AES_GCM_GHASH_MODE_WIDE
  tc_aes_gcm_multiply_wide(result, left, ctx->h);
#else
  tc_aes_gcm_multiply_bitwise(result, left, ctx->h);
#endif
}

void tc_aes_gcm_ghash_block(struct TC_AES_GCM_ctx* ctx, const uint8_t* block)
{
  unsigned i;

  for (i = 0; i < TC_AES_BLOCKLEN; ++i)
    ctx->s[i] ^= block[i];
#if TC_AES_GCM_GHASH_EFFECTIVE_MODE == TC_AES_GCM_GHASH_MODE_HARDWARE
  uint8_t value[TC_AES_BLOCKLEN];
  memcpy(value, ctx->s, TC_AES_BLOCKLEN);
  tc_aes_gcm_multiply(ctx->s, value, ctx);
  /* S xor block depends on H. Wipe it so it does not outlive the call. */
  TC_secure_zero(value, sizeof(value));
#else
  tc_aes_gcm_multiply(ctx->s, ctx->s, ctx);
#endif
}

#endif
