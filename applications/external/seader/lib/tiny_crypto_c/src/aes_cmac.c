/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * AES-CMAC (NIST SP 800-38B): one-shot, streaming and dynamic-key forms,
 * over the shared MAC core. */
#include "aes_mac_core_internal.h"
#include <string.h>

#if TC_AES_CMAC_STREAM_MASK || TC_AES_DYNAMIC_CMAC_PROVIDER
static TC_status tc_aes_cmac_update(const uint8_t* key, uint8_t rounds, uint8_t mac[16],
                                    uint8_t buffer[16], uint8_t* used, const uint8_t* data,
                                    size_t length)
{
  const tc_aes_block_key mac_key = {key, rounds};
  const tc_block_cipher cipher = tc_aes_block_cipher(&mac_key);
  return tc_mac_cbc_update(&cipher, mac, buffer, used, data, length, 1);
}

static TC_status tc_aes_cmac_final(const uint8_t* key, uint8_t rounds, uint8_t mac[16],
                                   uint8_t buffer[16], uint8_t used, const uint8_t k1[16],
                                   uint8_t tag[16])
{
  const tc_aes_block_key mac_key = {key, rounds};
  const tc_block_cipher cipher = tc_aes_block_cipher(&mac_key);
  return tc_mac_cmac_final(&cipher, mac, buffer, used, TC_AES_CMAC_SUBKEY(k1), tag);
}
#endif

#if TC_AES_DYNAMIC_CMAC_PROVIDER
TC_AES_DYNAMIC_INTERNAL void tc_aes_dynamic_cmac_clear(TC_AES_dynamic_CMAC* ctx)
{
  if (ctx)
    TC_secure_zero(ctx, sizeof *ctx);
}

TC_AES_DYNAMIC_INTERNAL TC_status tc_aes_dynamic_cmac_init(TC_AES_dynamic_CMAC* ctx, TC_bytes key,
                                                           unsigned widths)
{
  if (!ctx || tc_internal_init_input_inside(ctx, sizeof *ctx, key.data, key.length))
    return TC_ERROR;
  tc_aes_dynamic_cmac_clear(ctx);
  if (tc_aes_dynamic_key_init(&ctx->key, key, widths) != TC_OK)
    return TC_ERROR;
  if (tc_aes_cmac_generate_subkey(ctx->key.round_key, ctx->key.rounds, ctx->k1) != TC_OK) {
    tc_aes_dynamic_cmac_clear(ctx);
    return TC_ERROR;
  }
  return TC_OK;
}

TC_AES_DYNAMIC_INTERNAL TC_status tc_aes_dynamic_cmac_update(TC_AES_dynamic_CMAC* ctx,
                                                             TC_bytes data, unsigned widths)
{
  if (!tc_block_mode_args(ctx, sizeof *ctx, data.data, data.length, 1) ||
      !tc_aes_dynamic_key_valid(&ctx->key, widths) || ctx->used > TC_AES_BLOCKLEN)
    return TC_ERROR;
  if (tc_aes_cmac_update(ctx->key.round_key, ctx->key.rounds, ctx->mac, ctx->buffer, &ctx->used,
                         data.data, data.length) != TC_OK) {
    tc_aes_dynamic_cmac_clear(ctx);
    return TC_ERROR;
  }
  return TC_OK;
}

TC_AES_DYNAMIC_INTERNAL TC_status tc_aes_dynamic_cmac_final(TC_AES_dynamic_CMAC* ctx, TC_buffer tag,
                                                            unsigned widths)
{
  TC_status status;
  if (tag.capacity < TC_AES_BLOCKLEN ||
      !tc_block_mode_args(ctx, sizeof *ctx, tag.data, TC_AES_BLOCKLEN, 1) ||
      !tc_aes_dynamic_key_valid(&ctx->key, widths) || ctx->used > TC_AES_BLOCKLEN)
    return TC_ERROR;
  status = tc_aes_cmac_final(ctx->key.round_key, ctx->key.rounds, ctx->mac, ctx->buffer, ctx->used,
                             ctx->k1, tag.data);
  tc_aes_dynamic_cmac_clear(ctx);
  return status;
}

#endif

#if TC_AES_DYNAMIC_CMAC_MASK
TC_status TC_AES_dynamic_CMAC_init(TC_AES_dynamic_CMAC* ctx, TC_bytes key)
{
  return tc_aes_dynamic_cmac_init(ctx, key, TC_AES_DYNAMIC_CMAC_MASK);
}

TC_status TC_AES_dynamic_CMAC_update(TC_AES_dynamic_CMAC* ctx, TC_bytes data)
{
  return tc_aes_dynamic_cmac_update(ctx, data, TC_AES_DYNAMIC_CMAC_MASK);
}

TC_status TC_AES_dynamic_CMAC_final(TC_AES_dynamic_CMAC* ctx, TC_buffer tag)
{
  return tc_aes_dynamic_cmac_final(ctx, tag, TC_AES_DYNAMIC_CMAC_MASK);
}

void TC_AES_dynamic_CMAC_clear(TC_AES_dynamic_CMAC* ctx)
{
  tc_aes_dynamic_cmac_clear(ctx);
}
#endif

#if TC_AES_DYNAMIC_CMAC_VERIFY_MASK
TC_status TC_AES_dynamic_CMAC_verify(const TC_AES_dynamic_key* ctx, TC_bytes message, TC_bytes tag)
{
  if (tag.length != TC_AES_BLOCKLEN ||
      !tc_block_mode_args(ctx, sizeof *ctx, message.data, message.length, 1) ||
      !tc_block_mode_args(ctx, sizeof *ctx, tag.data, tag.length, 1) ||
      !tc_aes_dynamic_key_valid(ctx, TC_AES_DYNAMIC_CMAC_VERIFY_MASK))
    return TC_ERROR;
  const tc_aes_block_key key = {ctx->round_key, ctx->rounds};
  const tc_block_cipher cipher = tc_aes_block_cipher(&key);
  return tc_mac_cmac_verify(&cipher, TC_CMAC_RB_128, message, tag, 0);
}
#endif

#if TC_AES_CMAC_ONESHOT_MASK
static TC_status tc_aes_cmac_oneshot(TC_bytes key, TC_bytes msg, TC_buffer tag, TC_bytes expected,
                                     int verify, int short_tag, uint8_t* schedule, unsigned widths)
{
  if (!TC_AES_WIDTH_ALLOWED(widths, key.length) || !tc_internal_span_valid(key.data, key.length))
    return TC_ERROR;

  const tc_aes_block_key block_key = {schedule, tc_aes_round_count(key.length)};
  TC_status status = tc_aes_expand_variable(schedule, key);
  if (status == TC_OK) {
    const tc_block_cipher cipher = tc_aes_block_cipher(&block_key);
    status = verify ? tc_mac_cmac_verify(&cipher, TC_CMAC_RB_128, msg, expected, short_tag)
                    : tc_mac_cmac_oneshot(&cipher, TC_CMAC_RB_128, msg, tag, short_tag);
  }
  TC_secure_zero(schedule, (size_t)(block_key.rounds + 1u) * TC_AES_BLOCKLEN);
  return status;
}

#if TC_AES_CMAC_GENERATE_ONESHOT_MASK
static TC_status tc_aes_cmac_generate(TC_bytes key, TC_bytes msg, TC_buffer tag, int short_tag)
{
  uint8_t schedule[TC_AES_MAX_SCHEDULE_BYTES(TC_AES_CMAC_GENERATE_ONESHOT_MASK)];
  return tc_aes_cmac_oneshot(key, msg, tag, (TC_bytes){NULL, 0}, 0, short_tag, schedule,
                             TC_AES_CMAC_GENERATE_ONESHOT_MASK);
}

TC_status TC_AES_CMAC(TC_bytes key, TC_bytes msg, TC_buffer tag)
{
  return tc_aes_cmac_generate(key, msg, tag, 0);
}

TC_status TC_AES_CMAC_short_tag(TC_bytes key, TC_bytes msg, TC_buffer tag)
{
  return tc_aes_cmac_generate(key, msg, tag, 1);
}
#endif

#if TC_AES_CMAC_VERIFY_MASK
static TC_status tc_aes_cmac_verify_tag(TC_bytes key, TC_bytes msg, TC_bytes tag, int short_tag)
{
  uint8_t schedule[TC_AES_MAX_SCHEDULE_BYTES(TC_AES_CMAC_VERIFY_MASK)];
  return tc_aes_cmac_oneshot(key, msg, (TC_buffer){NULL, 0}, tag, 1, short_tag, schedule,
                             TC_AES_CMAC_VERIFY_MASK);
}

TC_status TC_AES_CMAC_verify(TC_bytes key, TC_bytes msg, TC_bytes tag)
{
  return tc_aes_cmac_verify_tag(key, msg, tag, 0);
}

TC_status TC_AES_CMAC_verify_short_tag(TC_bytes key, TC_bytes msg, TC_bytes tag)
{
  return tc_aes_cmac_verify_tag(key, msg, tag, 1);
}
#endif
#endif

#if TC_AES_CMAC_STREAM_MASK
#if TC_AES_CMAC_FIXED_STREAM
#define TC_AES_CMAC_STREAM_KEY(ctx) ((ctx)->key.round_key)
#define TC_AES_CMAC_STREAM_ROUNDS(ctx) TC_AES_FIXED_ROUNDS
#else
#define TC_AES_CMAC_STREAM_KEY(ctx) ((ctx)->round_key)
#define TC_AES_CMAC_STREAM_ROUNDS(ctx) ((ctx)->rounds)
#endif

#if !TC_AES_CMAC_KDF
static
#endif
    void tc_aes_cmac_stream_clear(struct TC_AES_CMAC_ctx* ctx)
{
  if (ctx)
    TC_secure_zero(ctx, sizeof(*ctx));
}

#if !TC_AES_CMAC_KDF
static
#endif
    TC_status tc_aes_cmac_stream_init(struct TC_AES_CMAC_ctx* ctx, TC_bytes key, unsigned widths)
{
  /* Check the whole context before clearing it. Clearing first would wipe a
   * key staged in k1, mac or buf and then key the context with zeros. */
  if (!ctx || tc_internal_init_input_inside(ctx, sizeof *ctx, key.data, key.length))
    return TC_ERROR;
  tc_aes_cmac_stream_clear(ctx);
  if (!TC_AES_WIDTH_ALLOWED(widths, key.length) || !tc_internal_span_valid(key.data, key.length))
    return TC_ERROR;
#if TC_AES_CMAC_FIXED_STREAM
  if (TC_AES_key_init(&ctx->key, key) != TC_OK)
    return TC_ERROR;
#else
  if (tc_aes_expand_variable(ctx->round_key, key) != TC_OK)
    return TC_ERROR;
  ctx->rounds = tc_aes_round_count(key.length);
#endif
  if (tc_aes_cmac_generate_subkey(TC_AES_CMAC_STREAM_KEY(ctx), TC_AES_CMAC_STREAM_ROUNDS(ctx),
                                  ctx->k1) != TC_OK) {
    tc_aes_cmac_stream_clear(ctx);
    return TC_ERROR;
  }
  ctx->active = 1;
  return TC_OK;
}

#if !TC_AES_CMAC_KDF
static
#endif
    TC_status tc_aes_cmac_stream_update(struct TC_AES_CMAC_ctx* ctx, TC_bytes data)
{
  if (!tc_block_mode_args(ctx, sizeof *ctx, data.data, data.length, 1) || ctx->active != 1 ||
      ctx->buf_len > TC_AES_BLOCKLEN)
    return TC_ERROR;
  if (tc_aes_cmac_update(TC_AES_CMAC_STREAM_KEY(ctx), TC_AES_CMAC_STREAM_ROUNDS(ctx), ctx->mac,
                         ctx->buf, &ctx->buf_len, data.data, data.length) != TC_OK) {
    tc_aes_cmac_stream_clear(ctx);
    return TC_ERROR;
  }
  return TC_OK;
}

#if TC_AES_CMAC_GENERATE_STREAM_MASK
TC_status TC_AES_CMAC_init(struct TC_AES_CMAC_ctx* ctx, TC_bytes key)
{
  return tc_aes_cmac_stream_init(ctx, key, TC_AES_CMAC_GENERATE_STREAM_MASK);
}

TC_status TC_AES_CMAC_set_iv(struct TC_AES_CMAC_ctx* ctx, TC_bytes iv)
{
  if (iv.length != TC_AES_BLOCKLEN ||
      !tc_block_mode_args(ctx, sizeof *ctx, iv.data, iv.length, 1) || ctx->active != 1 ||
      ctx->buf_len != 0)
    return TC_ERROR;
  memcpy(ctx->mac, iv.data, TC_AES_BLOCKLEN);
  return TC_OK;
}

TC_status TC_AES_CMAC_update(struct TC_AES_CMAC_ctx* ctx, TC_bytes data)
{
  return tc_aes_cmac_stream_update(ctx, data);
}

TC_status TC_AES_CMAC_final(struct TC_AES_CMAC_ctx* ctx, TC_buffer tag)
{
  TC_status status;
  if (tag.capacity < TC_AES_CMAC_TAG_MAX ||
      !tc_block_mode_args(ctx, sizeof *ctx, tag.data, TC_AES_CMAC_TAG_MAX, 1) || ctx->active != 1 ||
      ctx->buf_len > TC_AES_BLOCKLEN)
    return TC_ERROR;
  status = tc_aes_cmac_final(TC_AES_CMAC_STREAM_KEY(ctx), TC_AES_CMAC_STREAM_ROUNDS(ctx), ctx->mac,
                             ctx->buf, ctx->buf_len, ctx->k1, tag.data);
  /* The context is one-shot: it is cleared after success and failure. */
  tc_aes_cmac_stream_clear(ctx);
  return status;
}

void TC_AES_CMAC_ctx_clear(struct TC_AES_CMAC_ctx* ctx)
{
  tc_aes_cmac_stream_clear(ctx);
}
#endif

#if TC_AES_CMAC_KDF
TC_status tc_aes_cmac_final_keep(struct TC_AES_CMAC_ctx* ctx, uint8_t* tag)
{
  if (ctx->active != 1 || ctx->buf_len > TC_AES_BLOCKLEN)
    return TC_ERROR;
  const TC_status status =
      tc_aes_cmac_final(TC_AES_CMAC_STREAM_KEY(ctx), TC_AES_CMAC_STREAM_ROUNDS(ctx), ctx->mac,
                        ctx->buf, ctx->buf_len, ctx->k1, tag);
  if (status != TC_OK) {
    tc_aes_cmac_stream_clear(ctx);
    return status;
  }
  TC_secure_zero(ctx->mac, sizeof ctx->mac);
  TC_secure_zero(ctx->buf, sizeof ctx->buf);
  ctx->buf_len = 0;
  return TC_OK;
}
#endif

#endif /* CMAC */
