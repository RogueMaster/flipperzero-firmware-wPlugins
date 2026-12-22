// SPDX-License-Identifier: GPL-2.0-or-later
#include "des_bindings_internal.h"

#if TC_DES_BINDING_KEY_MASK
#include "des_internal.h"

#define TC_DES_SINGLE_SCHEDULE_BYTES (16u * sizeof(TC_DES_round_key) + 1u)
#define TC_DES_TRIPLE_SCHEDULE_BYTES (48u * sizeof(TC_DES_round_key) + 1u)
struct tc_des_schedule_alignment {
  uint8_t pad;
  TC_DES_round_key row;
};

static int tc_des_binding_aligned(const void* data)
{
  return data && (uintptr_t)data % offsetof(struct tc_des_schedule_alignment, row) == 0;
}

TC_status tc_des_binding_key_init(TC_buffer schedule, TC_bytes key)
{
  const unsigned width = tc_des_key_width(key.length);
  if (!(TC_DES_BINDING_KEY_MASK & width))
    return TC_RESULT_UNSUPPORTED;
  const size_t bytes = width == 1u ? TC_DES_SINGLE_SCHEDULE_BYTES : TC_DES_TRIPLE_SCHEDULE_BYTES;
  if (schedule.capacity != bytes || !tc_des_binding_aligned(schedule.data) ||
      !tc_block_mode_args(schedule.data, schedule.capacity, key.data, key.length, 1))
    return TC_RESULT_ARGUMENT;
#if TC_DES_REJECT_WEAK_KEYS
  if (tc_des_bundle_is_rejected(key.data, key.length))
    return TC_RESULT_ARGUMENT;
#endif
  tc_des_schedule_key((TC_DES_round_key*)(void*)schedule.data, key.data, key.length);
  schedule.data[bytes - 1u] = (uint8_t)key.length;
  return TC_OK;
}

static TC_status tc_des_binding_key(tc_des_block_key* view, TC_bytes schedule, unsigned widths)
{
  if (!tc_des_binding_aligned(schedule.data) || (schedule.length != TC_DES_SINGLE_SCHEDULE_BYTES &&
                                                 schedule.length != TC_DES_TRIPLE_SCHEDULE_BYTES))
    return TC_RESULT_ARGUMENT;
  const unsigned width = tc_des_key_width(schedule.data[schedule.length - 1u]);
  const int triple = schedule.length == TC_DES_TRIPLE_SCHEDULE_BYTES;
  if (width == 0 || (width != 1u) != triple)
    return TC_RESULT_ARGUMENT;
  if (!(widths & width))
    return TC_RESULT_UNSUPPORTED;
  view->schedule = schedule.data;
  view->triple = triple;
  return TC_OK;
}

#if TC_DES_BINDING_CBC_MASK || TC_DES_BINDING_STREAM_MASK
static TC_status tc_des_binding_stream_key(tc_des_block_key* key, TC_bytes schedule,
                                           const void* state, size_t state_size, TC_buffer data,
                                           unsigned widths, size_t alignment)
{
  const TC_status status = tc_des_binding_key(key, schedule, widths);
  if (status != TC_OK)
    return status;
  return tc_block_stream_args(state, state_size, schedule, data, alignment) ? TC_OK
                                                                            : TC_RESULT_ARGUMENT;
}
#endif

typedef TC_status (*tc_des_block_fn)(const void*, uint8_t*);

#if TC_DES_BINDING_BLOCK_MASK
static TC_status tc_des_binding_block(TC_bytes schedule, TC_buffer block, unsigned widths,
                                      tc_des_block_fn cipher)
{
  tc_des_block_key key;
  const TC_status status = tc_des_binding_key(&key, schedule, widths);
  if (status != TC_OK)
    return status;
  if (block.capacity != TC_DES_BLOCKLEN ||
      !tc_block_mode_args(schedule.data, schedule.length, block.data, block.capacity, 1))
    return TC_RESULT_ARGUMENT;
  const TC_status result = cipher(&key, block.data);
  if (result != TC_OK)
    TC_secure_zero(block.data, block.capacity);
  return result;
}
#endif

#if TC_DES_BINDING_MASK(BLOCK_ENCRYPT)
TC_status tc_des_binding_encrypt_block(TC_bytes schedule, TC_buffer block)
{
  return tc_des_binding_block(schedule, block, TC_DES_BINDING_MASK(BLOCK_ENCRYPT),
                              TC_DES_DESCRIPTOR_ENCRYPT);
}
#endif

#if TC_DES_BINDING_MASK(BLOCK_DECRYPT)
TC_status tc_des_binding_decrypt_block(TC_bytes schedule, TC_buffer block)
{
  return tc_des_binding_block(schedule, block, TC_DES_BINDING_MASK(BLOCK_DECRYPT),
                              TC_DES_DESCRIPTOR_DECRYPT);
}
#endif

#if TC_DES_BINDING_CBC_MASK
static TC_status tc_des_binding_cbc(TC_bytes schedule, tc_des_cbc_stream* stream, TC_buffer blocks,
                                    unsigned widths, tc_block_cbc_fn mode, tc_des_block_fn encrypt,
                                    tc_des_block_fn decrypt)
{
  tc_des_block_key key;
  const TC_status status = tc_des_binding_stream_key(&key, schedule, stream, sizeof *stream, blocks,
                                                     widths, TC_DES_BLOCKLEN);
  if (status != TC_OK)
    return status;
  const tc_block_cipher cipher = {TC_DES_BLOCKLEN, &key, encrypt, decrypt};
  return tc_block_binding_cbc(&cipher, mode, stream->iv, &stream->active, blocks);
}
#endif

#if TC_DES_BINDING_MASK(CBC_ENCRYPT)
TC_status tc_des_binding_cbc_encrypt(TC_bytes schedule, tc_des_cbc_stream* stream, TC_buffer blocks)
{
  return tc_des_binding_cbc(schedule, stream, blocks, TC_DES_BINDING_MASK(CBC_ENCRYPT),
                            tc_block_cbc_encrypt, TC_DES_DESCRIPTOR_ENCRYPT, NULL);
}
#endif

#if TC_DES_BINDING_MASK(CBC_DECRYPT)
TC_status tc_des_binding_cbc_decrypt(TC_bytes schedule, tc_des_cbc_stream* stream, TC_buffer blocks)
{
  return tc_des_binding_cbc(schedule, stream, blocks, TC_DES_BINDING_MASK(CBC_DECRYPT),
                            tc_block_cbc_decrypt, NULL, TC_DES_DESCRIPTOR_DECRYPT);
}
#endif

#if TC_DES_BINDING_MASK(CBC_ENCRYPT_INVERSE)
TC_status tc_des_binding_cbc_encrypt_inverse(TC_bytes schedule, tc_des_cbc_stream* stream,
                                             TC_buffer blocks)
{
  return tc_des_binding_cbc(schedule, stream, blocks, TC_DES_BINDING_MASK(CBC_ENCRYPT_INVERSE),
                            tc_block_cbc_encrypt, TC_DES_DESCRIPTOR_DECRYPT, NULL);
}
#endif

#if TC_DES_BINDING_MASK(CBC_DECRYPT_INVERSE)
TC_status tc_des_binding_cbc_decrypt_inverse(TC_bytes schedule, tc_des_cbc_stream* stream,
                                             TC_buffer blocks)
{
  return tc_des_binding_cbc(schedule, stream, blocks, TC_DES_BINDING_MASK(CBC_DECRYPT_INVERSE),
                            tc_block_cbc_decrypt, NULL, TC_DES_DESCRIPTOR_ENCRYPT);
}
#endif
#if TC_DES_BINDING_MASK(CTR)
TC_status tc_des_binding_ctr_apply(TC_bytes schedule, tc_des_ctr_stream* stream, TC_buffer data)
{
  tc_des_block_key key;
  const TC_status status = tc_des_binding_stream_key(&key, schedule, stream, sizeof *stream, data,
                                                     TC_DES_BINDING_MASK(CTR), 1);
  if (status != TC_OK)
    return status;
  const tc_block_ctr_state state = {stream->counter, stream->keystream, &stream->used,
                                    &stream->exhausted};
  const tc_block_cipher cipher = tc_des_block_cipher(&key);
  return tc_block_binding_ctr(&cipher, &state, stream, sizeof *stream, data);
}
#endif

#if TC_DES_BINDING_MASK(OFB)
TC_status tc_des_binding_ofb_apply(TC_bytes schedule, tc_des_ofb_stream* stream, TC_buffer data)
{
  tc_des_block_key key;
  const TC_status status = tc_des_binding_stream_key(&key, schedule, stream, sizeof *stream, data,
                                                     TC_DES_BINDING_MASK(OFB), 1);
  if (status != TC_OK)
    return status;
  const tc_block_cipher cipher = tc_des_block_cipher(&key);
  return tc_block_binding_ofb(&cipher, stream->feedback, &stream->used, stream, sizeof *stream,
                              data);
}
#endif

#if TC_DES_BINDING_CFB_MASK(1)
static TC_status tc_des_binding_cfb1(TC_bytes schedule, tc_des_cfb_stream* stream, TC_buffer data,
                                     size_t bit_length, unsigned widths, int decrypt)
{
  const size_t bytes = tc_des_cfb1_bytes(bit_length);
  if (data.capacity < bytes)
    return TC_RESULT_ARGUMENT;
  tc_des_block_key key;
  const TC_status status = tc_des_binding_stream_key(&key, schedule, stream, sizeof *stream,
                                                     (TC_buffer){data.data, bytes}, widths, 1);
  if (status != TC_OK)
    return status;
  return tc_des_cfb1_apply(&key, stream->iv, data.data, bit_length, decrypt);
}
#endif

#if TC_DES_BINDING_CFB_MASK(8)
static TC_status tc_des_binding_cfb8(TC_bytes schedule, tc_des_cfb_stream* stream, TC_buffer data,
                                     unsigned widths, int decrypt)
{
  tc_des_block_key key;
  const TC_status status =
      tc_des_binding_stream_key(&key, schedule, stream, sizeof *stream, data, widths, 1);
  if (status != TC_OK)
    return status;
  return tc_des_cfb8_apply(&key, stream->iv, data.data, data.capacity, decrypt);
}
#endif

#if TC_DES_BINDING_CFB_MASK(64)
static TC_status tc_des_binding_cfb64(TC_bytes schedule, tc_des_cfb64_stream* stream,
                                      TC_buffer data, unsigned widths, int decrypt)
{
  tc_des_block_key key;
  const TC_status status =
      tc_des_binding_stream_key(&key, schedule, stream, sizeof *stream, data, widths, 1);
  if (status != TC_OK)
    return status;
  if (stream->finished != 0)
    return TC_RESULT_ARGUMENT;
  return tc_des_cfb64_apply(&key, stream->iv, &stream->finished, data.data, data.capacity, decrypt);
}
#endif

#if TC_DES_BINDING_MASK(CFB1_ENCRYPT)
TC_status tc_des_binding_cfb1_encrypt(TC_bytes schedule, tc_des_cfb_stream* stream, TC_buffer data,
                                      size_t bit_length)
{
  return tc_des_binding_cfb1(schedule, stream, data, bit_length, TC_DES_BINDING_MASK(CFB1_ENCRYPT),
                             0);
}
#endif

#if TC_DES_BINDING_MASK(CFB1_DECRYPT)
TC_status tc_des_binding_cfb1_decrypt(TC_bytes schedule, tc_des_cfb_stream* stream, TC_buffer data,
                                      size_t bit_length)
{
  return tc_des_binding_cfb1(schedule, stream, data, bit_length, TC_DES_BINDING_MASK(CFB1_DECRYPT),
                             1);
}
#endif

#if TC_DES_BINDING_MASK(CFB8_ENCRYPT)
TC_status tc_des_binding_cfb8_encrypt(TC_bytes schedule, tc_des_cfb_stream* stream, TC_buffer data)
{
  return tc_des_binding_cfb8(schedule, stream, data, TC_DES_BINDING_MASK(CFB8_ENCRYPT), 0);
}
#endif

#if TC_DES_BINDING_MASK(CFB8_DECRYPT)
TC_status tc_des_binding_cfb8_decrypt(TC_bytes schedule, tc_des_cfb_stream* stream, TC_buffer data)
{
  return tc_des_binding_cfb8(schedule, stream, data, TC_DES_BINDING_MASK(CFB8_DECRYPT), 1);
}
#endif

#if TC_DES_BINDING_MASK(CFB64_ENCRYPT)
TC_status tc_des_binding_cfb64_encrypt(TC_bytes schedule, tc_des_cfb64_stream* stream,
                                       TC_buffer data)
{
  return tc_des_binding_cfb64(schedule, stream, data, TC_DES_BINDING_MASK(CFB64_ENCRYPT), 0);
}
#endif

#if TC_DES_BINDING_MASK(CFB64_DECRYPT)
TC_status tc_des_binding_cfb64_decrypt(TC_bytes schedule, tc_des_cfb64_stream* stream,
                                       TC_buffer data)
{
  return tc_des_binding_cfb64(schedule, stream, data, TC_DES_BINDING_MASK(CFB64_DECRYPT), 1);
}
#endif
#endif
