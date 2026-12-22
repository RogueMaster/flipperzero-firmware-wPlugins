/* SPDX-License-Identifier: GPL-2.0-or-later
 * Block primitives and streaming modes for independently sized keys. */
#include "aes_bindings_internal.h"
#if TC_ENABLE_AES && TC_AES_BINDING_KEY_MASK
#include "aes_internal.h"

TC_status tc_aes_binding_key_init(TC_buffer schedule, TC_bytes key)
{
  if (!TC_AES_WIDTH_ALLOWED(TC_AES_BINDING_KEY_MASK, key.length) ||
      schedule.capacity != (key.length / 4u + 7u) * TC_AES_BLOCKLEN ||
      !tc_block_mode_args(schedule.data, schedule.capacity, key.data, key.length, 1))
    return TC_RESULT_ARGUMENT;
  return tc_aes_expand_variable(schedule.data, key);
}

static TC_status tc_aes_binding_key(tc_aes_block_key* view, TC_bytes schedule, unsigned widths)
{
  if (schedule.data == NULL || schedule.length < TC_AES_MAX_SCHEDULE_BYTES(1) ||
      schedule.length > TC_AES_MAX_SCHEDULE_BYTES(4) || schedule.length % TC_AES_BLOCKLEN != 0)
    return TC_RESULT_ARGUMENT;
  const size_t key_bytes = (schedule.length / TC_AES_BLOCKLEN - 7u) * 4u;
  if (!TC_AES_WIDTH_ALLOWED(widths, key_bytes))
    return TC_RESULT_UNSUPPORTED;

  view->round_key = schedule.data;
  view->rounds = (uint8_t)(schedule.length / TC_AES_BLOCKLEN - 1u);
  return TC_OK;
}

#if TC_AES_BINDING_BLOCK_MASK
static TC_status tc_aes_binding_block(TC_bytes schedule, TC_buffer block, unsigned widths,
                                      TC_status (*cipher)(state_t*, const uint8_t*, uint8_t))
{
  tc_aes_block_key key;
  TC_status status = tc_aes_binding_key(&key, schedule, widths);
  if (status != TC_OK)
    return status;
  if (block.capacity != TC_AES_BLOCKLEN ||
      !tc_block_mode_args(schedule.data, schedule.length, block.data, block.capacity, 1))
    return TC_RESULT_ARGUMENT;

  status = cipher((state_t*)block.data, key.round_key, key.rounds);
  if (status != TC_OK)
    TC_secure_zero(block.data, block.capacity);
  return status;
}
#endif

#if TC_AES_BLOCK_ENCRYPT_MASK
TC_status tc_aes_binding_encrypt_block(TC_bytes schedule, TC_buffer block)
{
  return tc_aes_binding_block(schedule, block, TC_AES_BLOCK_ENCRYPT_MASK, tc_aes_cipher_rounds);
}
#endif

#if TC_AES_BLOCK_DECRYPT_MASK
TC_status tc_aes_binding_decrypt_block(TC_bytes schedule, TC_buffer block)
{
  return tc_aes_binding_block(schedule, block, TC_AES_BLOCK_DECRYPT_MASK, tc_aes_inverse_rounds);
}
#endif

#if TC_AES_IV_MODE_MASK
static TC_status tc_aes_iv_key(tc_aes_block_key* view, TC_bytes schedule, const void* state,
                               size_t state_size, TC_buffer payload, unsigned widths,
                               size_t alignment)
{
  const TC_status status = tc_aes_binding_key(view, schedule, widths);
  if (status != TC_OK)
    return status;
  return tc_block_stream_args(state, state_size, schedule, payload, alignment) ? TC_OK
                                                                               : TC_RESULT_ARGUMENT;
}
#endif

#if TC_AES_CBC_ENCRYPT_MASK
TC_status tc_aes_iv_cbc_encrypt(TC_bytes schedule, tc_aes_cbc_stream* stream, TC_buffer blocks)
{
  tc_aes_block_key key;
  TC_status status = tc_aes_iv_key(&key, schedule, stream, sizeof *stream, blocks,
                                   TC_AES_CBC_ENCRYPT_MASK, TC_AES_BLOCKLEN);
  if (status != TC_OK)
    return status;
  const tc_block_cipher cipher = tc_aes_block_cipher(&key);
  return tc_block_binding_cbc(&cipher, tc_block_cbc_encrypt, stream->iv, &stream->active, blocks);
}
#endif

#if TC_AES_CBC_DECRYPT_MASK
TC_status tc_aes_iv_cbc_decrypt(TC_bytes schedule, tc_aes_cbc_stream* stream, TC_buffer blocks)
{
  tc_aes_block_key key;
  TC_status status = tc_aes_iv_key(&key, schedule, stream, sizeof *stream, blocks,
                                   TC_AES_CBC_DECRYPT_MASK, TC_AES_BLOCKLEN);
  if (status != TC_OK)
    return status;
  const tc_block_cipher cipher = tc_aes_block_cipher_inverse(&key);
  return tc_block_binding_cbc(&cipher, tc_block_cbc_decrypt, stream->iv, &stream->active, blocks);
}
#endif

#if TC_AES_CTR_MASK
TC_status tc_aes_iv_ctr_apply(TC_bytes schedule, tc_aes_ctr_stream* stream, TC_buffer payload)
{
  tc_aes_block_key key;
  TC_status status =
      tc_aes_iv_key(&key, schedule, stream, sizeof *stream, payload, TC_AES_CTR_MASK, 1);
  if (status != TC_OK)
    return status;

  const tc_block_ctr_state state = {stream->counter, stream->keystream, &stream->used,
                                    &stream->exhausted};
  const tc_block_cipher cipher = tc_aes_block_cipher(&key);
  return tc_block_binding_ctr(&cipher, &state, stream, sizeof *stream, payload);
}
#endif

#if TC_AES_OFB_MASK
TC_status tc_aes_iv_ofb_apply(TC_bytes schedule, tc_aes_ofb_stream* stream, TC_buffer payload)
{
  tc_aes_block_key key;
  TC_status status =
      tc_aes_iv_key(&key, schedule, stream, sizeof *stream, payload, TC_AES_OFB_MASK, 1);
  if (status != TC_OK)
    return status;
  const tc_block_cipher cipher = tc_aes_block_cipher(&key);
  return tc_block_binding_ofb(&cipher, stream->feedback, &stream->used, stream, sizeof *stream,
                              payload);
}
#endif
#endif
