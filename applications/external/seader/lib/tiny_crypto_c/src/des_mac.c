/*
 * SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * DES message authentication: CMAC (NIST SP 800-38B) and ISO/IEC 9797-1
 * MAC algorithms 1 and 3. Algorithm 3 also takes a three-key retail-MAC
 * extension.
 */

#include <string.h>
#include <tiny_crypto/des.h>
#include "internal.h"
#include "des_internal.h"
#include "des_iso9797_internal.h"
#include "mac_core_internal.h"

/*****************************************************************************/
/* Public Functions: DES / 3DES CMAC (NIST SP 800-38B)                      */
/*****************************************************************************/
#if TC_DES_CMAC_STREAM_MASK || TC_DES_CMAC_GENERATE_ONESHOT_MASK || TC_DES_CMAC_VERIFY_MASK

#if TC_DES_CMAC_STREAM_MASK
/* DES-CMAC finalization subkey with the GF(2^64) doubling. */
#define TC_DES_CMAC_SUBKEY(k1) (&(const tc_mac_subkey){(k1), TC_CMAC_RB_64, 0})

/* CMAC needs only the raw block cipher, so the context schedules keys and
   chains blocks itself. CMAC must keep working with the optional ECB/CBC/TDES
   mode gates compiled out. */
static tc_block_cipher tc_des_cmac_cipher(const struct TC_DES_CMAC_ctx* ctx, tc_des_block_key* key)
{
#if (TC_DES_CMAC_STREAM_MASK & 6)
  key->schedule = ctx->keys.schedule;
#else
  key->schedule = ctx->schedule;
#endif
  key->triple = ctx->triple;
  return tc_des_block_cipher(key);
}

#endif

/* Validate a DES or TDEA CMAC key and schedule it. Returns 0 for a NULL key
 * with a length, a length other than 8, 16 or 24, or a key refused under
 * TC_DES_REJECT_WEAK_KEYS. */
static int tc_des_cmac_schedule(TC_bytes key, TC_DES_round_key* schedule, uint8_t* triple,
                                unsigned widths)
{
  const unsigned width = tc_des_key_width(key.length);
  if ((widths & width) == 0 || !tc_internal_span_valid(key.data, key.length))
    return 0;
#if TC_DES_REJECT_WEAK_KEYS
  if (tc_des_bundle_is_rejected(key.data, key.length))
    return 0;
#endif
  *triple = (uint8_t)(key.length != TC_DES_KEYLEN);
  tc_des_schedule_key(schedule, key.data, key.length);
  return 1;
}

#if TC_DES_CMAC_STREAM_MASK
static void tc_des_cmac_clear(struct TC_DES_CMAC_ctx* ctx)
{
  if (ctx != NULL)
    TC_secure_zero(ctx, sizeof *ctx);
}

static TC_status tc_des_cmac_init(struct TC_DES_CMAC_ctx* ctx, TC_bytes key, unsigned widths)
{
  if (ctx == NULL || tc_internal_init_input_inside(ctx, sizeof *ctx, key.data, key.length))
    return TC_ERROR;
  tc_des_cmac_clear(ctx);
#if (TC_DES_CMAC_STREAM_MASK & 6)
  TC_DES_round_key* schedule = ctx->keys.schedule;
#else
  TC_DES_round_key* schedule = ctx->schedule;
#endif
  if (!tc_des_cmac_schedule(key, schedule, &ctx->triple, widths))
    return TC_ERROR;
  tc_des_block_key mac_key;
  const tc_block_cipher cipher = tc_des_cmac_cipher(ctx, &mac_key);
  if (tc_mac_derive_subkeys(&cipher, TC_CMAC_RB_64, 0, ctx->k1, NULL) != TC_OK) {
    tc_des_cmac_clear(ctx);
    return TC_ERROR;
  }
  ctx->active = 1;
  return TC_OK;
}

static TC_status tc_des_cmac_update(struct TC_DES_CMAC_ctx* ctx, TC_bytes data)
{
  tc_des_block_key key;
  if (!tc_block_mode_args(ctx, sizeof *ctx, data.data, data.length, 1) || ctx->active != 1 ||
      ctx->buf_len > TC_DES_BLOCKLEN)
    return TC_ERROR;
  const tc_block_cipher cipher = tc_des_cmac_cipher(ctx, &key);
  if (tc_mac_cbc_update(&cipher, ctx->mac, ctx->buf, &ctx->buf_len, data.data, data.length, 1) !=
      TC_OK) {
    tc_des_cmac_clear(ctx);
    return TC_ERROR;
  }
  return TC_OK;
}

#endif

#if TC_DES_CMAC_GENERATE_STREAM_MASK
TC_status TC_DES_CMAC_init(struct TC_DES_CMAC_ctx* ctx, TC_bytes key)
{
  return tc_des_cmac_init(ctx, key, TC_DES_CMAC_GENERATE_STREAM_MASK);
}

TC_status TC_DES_CMAC_set_iv(struct TC_DES_CMAC_ctx* ctx, TC_bytes iv)
{
  if (iv.length != TC_DES_BLOCKLEN ||
      !tc_block_mode_args(ctx, sizeof *ctx, iv.data, iv.length, 1) || ctx->active != 1 ||
      ctx->buf_len != 0)
    return TC_ERROR;
  memcpy(ctx->mac, iv.data, TC_DES_BLOCKLEN);
  return TC_OK;
}

TC_status TC_DES_CMAC_update(struct TC_DES_CMAC_ctx* ctx, TC_bytes data)
{
  return tc_des_cmac_update(ctx, data);
}

TC_status TC_DES_CMAC_final(struct TC_DES_CMAC_ctx* ctx, TC_buffer tag)
{
  tc_des_block_key key;
  if (tag.capacity < TC_DES_CMAC_TAG_MAX ||
      !tc_block_mode_args(ctx, sizeof *ctx, tag.data, TC_DES_CMAC_TAG_MAX, 1) || ctx->active != 1 ||
      ctx->buf_len > TC_DES_BLOCKLEN)
    return TC_ERROR;
  const tc_block_cipher cipher = tc_des_cmac_cipher(ctx, &key);
  const TC_status status = tc_mac_cmac_final(&cipher, ctx->mac, ctx->buf, ctx->buf_len,
                                             TC_DES_CMAC_SUBKEY(ctx->k1), tag.data);
  /* The context is one-shot: it is cleared after success and failure. */
  tc_des_cmac_clear(ctx);
  return status;
}

void TC_DES_CMAC_ctx_clear(struct TC_DES_CMAC_ctx* ctx)
{
  tc_des_cmac_clear(ctx);
}
#endif

#if TC_DES_CMAC_KDF
TC_status tc_des_cmac_kdf_init(struct TC_DES_CMAC_ctx* ctx, TC_bytes key, unsigned widths)
{
  return tc_des_cmac_init(ctx, key, widths);
}

TC_status tc_des_cmac_kdf_update(struct TC_DES_CMAC_ctx* ctx, TC_bytes data)
{
  return tc_des_cmac_update(ctx, data);
}

void tc_des_cmac_kdf_clear(struct TC_DES_CMAC_ctx* ctx)
{
  tc_des_cmac_clear(ctx);
}

TC_status tc_des_cmac_final_keep(struct TC_DES_CMAC_ctx* ctx, uint8_t* tag)
{
  tc_des_block_key key;
  if (ctx->active != 1 || ctx->buf_len > TC_DES_BLOCKLEN)
    return TC_ERROR;
  const tc_block_cipher cipher = tc_des_cmac_cipher(ctx, &key);
  const TC_status status = tc_mac_cmac_final(&cipher, ctx->mac, ctx->buf, ctx->buf_len,
                                             TC_DES_CMAC_SUBKEY(ctx->k1), tag);
  if (status != TC_OK) {
    tc_des_cmac_clear(ctx);
    return status;
  }
  TC_secure_zero(ctx->mac, sizeof ctx->mac);
  TC_secure_zero(ctx->buf, sizeof ctx->buf);
  ctx->buf_len = 0;
  return TC_OK;
}
#endif

#if TC_DES_CMAC_GENERATE_ONESHOT_MASK
static TC_status tc_des_cmac_generate(TC_bytes key, TC_bytes msg, TC_buffer tag, int short_tag)
{
  TC_DES_round_key schedule[(TC_DES_CMAC_GENERATE_ONESHOT_MASK & 6) ? 48 : 16];
  uint8_t triple;
  TC_status status = TC_ERROR;
  if (tc_des_cmac_schedule(key, schedule, &triple, TC_DES_CMAC_GENERATE_ONESHOT_MASK)) {
    const tc_des_block_key block_key = {schedule, triple};
    const tc_block_cipher cipher = tc_des_block_cipher(&block_key);
    status = tc_mac_cmac_oneshot(&cipher, TC_CMAC_RB_64, msg, tag, short_tag);
  }
  TC_secure_zero(schedule, sizeof schedule);
  return status;
}

TC_status TC_DES_CMAC(TC_bytes key, TC_bytes msg, TC_buffer tag)
{
  return tc_des_cmac_generate(key, msg, tag, 0);
}

TC_status TC_DES_CMAC_short_tag(TC_bytes key, TC_bytes msg, TC_buffer tag)
{
  return tc_des_cmac_generate(key, msg, tag, 1);
}
#endif

#if TC_DES_CMAC_VERIFY_MASK
static TC_status tc_des_cmac_verify(TC_bytes key, TC_bytes msg, TC_bytes tag, int short_tag)
{
  TC_DES_round_key schedule[(TC_DES_CMAC_VERIFY_MASK & 6) ? 48 : 16];
  uint8_t triple;
  TC_status status = TC_ERROR;
  if (tc_des_cmac_schedule(key, schedule, &triple, TC_DES_CMAC_VERIFY_MASK)) {
    const tc_des_block_key block_key = {schedule, triple};
    const tc_block_cipher cipher = tc_des_block_cipher(&block_key);
    status = tc_mac_cmac_verify(&cipher, TC_CMAC_RB_64, msg, tag, short_tag);
  }
  TC_secure_zero(schedule, sizeof schedule);
  return status;
}

TC_status TC_DES_CMAC_verify(TC_bytes key, TC_bytes msg, TC_bytes tag)
{
  return tc_des_cmac_verify(key, msg, tag, 0);
}

TC_status TC_DES_CMAC_verify_short_tag(TC_bytes key, TC_bytes msg, TC_bytes tag)
{
  return tc_des_cmac_verify(key, msg, tag, 1);
}
#endif

#endif /* DES-CMAC */

#if TC_DES_ISO9797_MASK
#if TC_DES_ISO9797_WIDE_SCHEDULE
#define TC_DES_ISO9797_SCHEDULE(ctx) ((ctx)->keys.schedule)
#else
#define TC_DES_ISO9797_SCHEDULE(ctx) ((ctx)->schedule)
#endif

static void tc_des_iso9797_clear(struct TC_DES_ISO9797_ctx* ctx)
{
  if (ctx != NULL)
    TC_secure_zero(ctx, sizeof *ctx);
}

static TC_status tc_des_iso9797_init(struct TC_DES_ISO9797_ctx* ctx,
                                     TC_DES_ISO9797_algorithm algorithm,
                                     TC_DES_ISO9797_padding padding, TC_bytes key,
                                     tc_iso9797_operation operation)
{
  if (ctx == NULL || tc_internal_init_input_inside(ctx, sizeof *ctx, key.data, key.length))
    return TC_ERROR;
  tc_des_iso9797_clear(ctx);
  if (!tc_internal_span_valid(key.data, key.length) ||
      !tc_des_iso9797_selected((uint32_t)algorithm, (uint32_t)padding, key.length, operation))
    return TC_ERROR;

  /* Adjacent equal effective keys collapse a DES stage. */
  uint8_t degenerate = (uint8_t)tc_des_keys_equal(key.data, key.data + TC_DES_KEYLEN);
  if (key.length == TC_DES_KEYLEN_3KEY)
    degenerate |=
        (uint8_t)tc_des_keys_equal(key.data + TC_DES_KEYLEN, key.data + TC_DES_KEYLEN_2KEY);
  if (degenerate)
    return TC_ERROR;
#if TC_DES_REJECT_WEAK_KEYS
  if (tc_des_bundle_is_rejected(key.data, key.length))
    return TC_ERROR;
#endif

  TC_DES_round_key* schedule = TC_DES_ISO9797_SCHEDULE(ctx);
#if TC_DES_ISO9797_CBC_MASK
  if (algorithm == TC_DES_ISO9797_ALG1)
    tc_des_schedule_key(schedule, key.data, key.length);
#endif
#if TC_DES_ISO9797_RETAIL_MASK
#if TC_DES_ISO9797_CBC_MASK
  else
#endif
  {
    tc_des_key_schedule(&schedule[0], key.data);
    tc_des_key_schedule(&schedule[16], key.data + TC_DES_KEYLEN);
#if TC_DES_ISO9797_VARIANT_MASK(ALG3_TDEA3)
    if (algorithm == TC_DES_ISO9797_ALG3_3KEY_EXTENSION)
      tc_des_key_schedule(&schedule[32], key.data + TC_DES_KEYLEN_2KEY);
#endif
  }
#endif

  ctx->algorithm = (uint16_t)algorithm;
  ctx->padding = (uint8_t)padding;
  ctx->active = 1;
  return TC_OK;
}

static tc_block_cipher tc_des_iso9797_cipher(const struct TC_DES_ISO9797_ctx* ctx,
                                             tc_des_block_key* key)
{
  key->schedule = TC_DES_ISO9797_SCHEDULE(ctx);
#if TC_DES_ISO9797_CBC_MASK
  key->triple = ctx->algorithm == TC_DES_ISO9797_ALG1;
#else
  key->triple = 0;
#endif
  return tc_des_block_cipher(key);
}

static TC_status tc_des_iso9797_update(struct TC_DES_ISO9797_ctx* ctx, TC_bytes msg)
{
  if (!tc_block_mode_args(ctx, sizeof *ctx, msg.data, msg.length, 1) || ctx->active != 1 ||
      ctx->used >= TC_DES_BLOCKLEN)
    return TC_ERROR;
  if (msg.length)
    ctx->nonempty = 1;
  tc_des_block_key key;
  const tc_block_cipher cipher = tc_des_iso9797_cipher(ctx, &key);
  if (tc_mac_cbc_update(&cipher, ctx->mac, ctx->buf, &ctx->used, msg.data, msg.length, 0) !=
      TC_OK) {
    tc_des_iso9797_clear(ctx);
    return TC_ERROR;
  }
  return TC_OK;
}

#if TC_DES_ISO9797_RETAIL_MASK
/* Output transformation 3 applies D(K2), then E(K1) for Algorithm 3 or
 * E(K3) for the three-key extension. */
static void tc_des_iso9797_retail_transform(struct TC_DES_ISO9797_ctx* ctx)
{
  const TC_DES_round_key* schedule =
      (const TC_DES_round_key*)(const void*)TC_DES_ISO9797_SCHEDULE(ctx);
  const TC_DES_round_key* last = schedule;
#if TC_DES_ISO9797_VARIANT_MASK(ALG3_TDEA3)
  if (ctx->algorithm == TC_DES_ISO9797_ALG3_3KEY_EXTENSION)
    last = &schedule[32];
#endif
  tc_des_retail_mac_finish(schedule, last, ctx->mac);
}
#endif

static TC_status tc_des_iso9797_final(struct TC_DES_ISO9797_ctx* ctx, TC_buffer tag)
{
  if (tag.capacity < TC_DES_BLOCKLEN ||
      !tc_block_mode_args(ctx, sizeof *ctx, tag.data, TC_DES_BLOCKLEN, 1) || ctx->active != 1 ||
      ctx->used >= TC_DES_BLOCKLEN)
    return TC_ERROR;
#if TC_DES_ISO9797_MASK & 1
  if (ctx->padding == TC_DES_ISO9797_PAD_NONE && (ctx->used != 0 || !ctx->nonempty)) {
    tc_des_iso9797_clear(ctx);
    return TC_ERROR;
  }
#endif
#if TC_DES_ISO9797_MASK & 6
  tc_des_block_key key;
  const tc_block_cipher cipher = tc_des_iso9797_cipher(ctx, &key);
  TC_status status = TC_OK;
#if TC_DES_ISO9797_MASK & 2
  if (ctx->padding == TC_DES_ISO9797_PAD1 && (ctx->used || !ctx->nonempty)) {
    memset(ctx->buf + ctx->used, 0, TC_DES_BLOCKLEN - ctx->used);
    status = tc_mac_cbc_block(&cipher, ctx->mac, ctx->buf);
  }
#endif
#if TC_DES_ISO9797_MASK & 4
  if (ctx->padding == TC_DES_ISO9797_PAD2) {
    ctx->buf[ctx->used] = 0x80;
    memset(ctx->buf + ctx->used + 1, 0, TC_DES_BLOCKLEN - ctx->used - 1);
    status = tc_mac_cbc_block(&cipher, ctx->mac, ctx->buf);
  }
#endif
  if (status != TC_OK) {
    tc_des_iso9797_clear(ctx);
    return TC_ERROR;
  }
#endif
#if TC_DES_ISO9797_RETAIL_MASK
#if TC_DES_ISO9797_CBC_MASK
  if (ctx->algorithm != TC_DES_ISO9797_ALG1)
#endif
    tc_des_iso9797_retail_transform(ctx);
#endif
  memcpy(tag.data, ctx->mac, TC_DES_BLOCKLEN);
  tc_des_iso9797_clear(ctx);
  return TC_OK;
}

#if TC_DES_ISO9797_DIRECTION_MASK(GENERATE_ONESHOT) || TC_DES_ISO9797_DIRECTION_MASK(VERIFY)
static TC_status tc_des_iso9797_compute(TC_DES_ISO9797_algorithm algorithm,
                                        TC_DES_ISO9797_padding padding, TC_bytes key, TC_bytes msg,
                                        TC_buffer tag, tc_iso9797_operation operation)
{
  struct TC_DES_ISO9797_ctx ctx;
  if (tc_des_iso9797_init(&ctx, algorithm, padding, key, operation) != TC_OK)
    return TC_ERROR;
  uint8_t full[TC_DES_BLOCKLEN];
  TC_status status = tc_des_iso9797_update(&ctx, msg);
  if (status == TC_OK)
    status = tc_des_iso9797_final(&ctx, (TC_buffer){full, sizeof full});
  else
    tc_des_iso9797_clear(&ctx);
  if (status == TC_OK)
    memcpy(tag.data, full, tag.capacity);
  TC_secure_zero(full, sizeof full);
  return status;
}

#endif

#if TC_DES_ISO9797_DIRECTION_MASK(GENERATE_STREAM)
TC_status TC_DES_ISO9797_init(struct TC_DES_ISO9797_ctx* ctx, TC_DES_ISO9797_algorithm algorithm,
                              TC_DES_ISO9797_padding padding, TC_bytes key)
{
  return tc_des_iso9797_init(ctx, algorithm, padding, key, TC_ISO9797_STREAM);
}

TC_status TC_DES_ISO9797_update(struct TC_DES_ISO9797_ctx* ctx, TC_bytes msg)
{
  return tc_des_iso9797_update(ctx, msg);
}

TC_status TC_DES_ISO9797_final(struct TC_DES_ISO9797_ctx* ctx, TC_buffer tag)
{
  return tc_des_iso9797_final(ctx, tag);
}

void TC_DES_ISO9797_ctx_clear(struct TC_DES_ISO9797_ctx* ctx)
{
  tc_des_iso9797_clear(ctx);
}

#endif

#if TC_DES_ISO9797_DIRECTION_MASK(GENERATE_ONESHOT)
TC_status TC_DES_ISO9797_MAC(TC_DES_ISO9797_algorithm algorithm, TC_DES_ISO9797_padding padding,
                             TC_bytes key, TC_bytes msg, TC_buffer tag)
{
  if (!tag.data || !tc_des_iso9797_tag_length(tag.capacity, 0) ||
      !tc_internal_span_valid(msg.data, msg.length))
    return TC_ERROR;
  return tc_des_iso9797_compute(algorithm, padding, key, msg, tag, TC_ISO9797_ONESHOT);
}

TC_status TC_DES_ISO9797_MAC_short_tag(TC_DES_ISO9797_algorithm algorithm,
                                       TC_DES_ISO9797_padding padding, TC_bytes key, TC_bytes msg,
                                       TC_buffer tag)
{
  if (!tag.data || !tc_des_iso9797_tag_length(tag.capacity, 1) ||
      !tc_internal_span_valid(msg.data, msg.length))
    return TC_ERROR;
  return tc_des_iso9797_compute(algorithm, padding, key, msg, tag, TC_ISO9797_ONESHOT);
}
#endif

#if TC_DES_ISO9797_DIRECTION_MASK(VERIFY)
static TC_status tc_des_iso9797_verify(TC_DES_ISO9797_algorithm algorithm,
                                       TC_DES_ISO9797_padding padding, TC_bytes key, TC_bytes msg,
                                       TC_bytes tag, int short_tag)
{
  if (!tag.data || !tc_des_iso9797_tag_length(tag.length, short_tag) ||
      !tc_internal_span_valid(msg.data, msg.length))
    return TC_ERROR;
  uint8_t full[TC_DES_BLOCKLEN];
  const TC_status status = tc_des_iso9797_compute(algorithm, padding, key, msg,
                                                  (TC_buffer){full, tag.length}, TC_ISO9797_VERIFY);
  return tc_internal_verify_tag(status, full, sizeof full, tag.data, tag.length);
}

TC_status TC_DES_ISO9797_verify(TC_DES_ISO9797_algorithm algorithm, TC_DES_ISO9797_padding padding,
                                TC_bytes key, TC_bytes msg, TC_bytes tag)
{
  return tc_des_iso9797_verify(algorithm, padding, key, msg, tag, 0);
}

TC_status TC_DES_ISO9797_verify_short_tag(TC_DES_ISO9797_algorithm algorithm,
                                          TC_DES_ISO9797_padding padding, TC_bytes key,
                                          TC_bytes msg, TC_bytes tag)
{
  return tc_des_iso9797_verify(algorithm, padding, key, msg, tag, 1);
}
#endif
#endif /* TC_DES_ISO9797_MASK */
