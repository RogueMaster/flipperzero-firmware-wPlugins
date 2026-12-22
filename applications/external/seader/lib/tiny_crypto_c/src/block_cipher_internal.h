/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Block cipher descriptor shared by the AES and DES confidentiality modes
 * (block_modes.c) and the block-cipher MACs (mac_core.c), and the argument
 * rule every mode and MAC entry applies. */
#ifndef TC_BLOCK_CIPHER_INTERNAL_H_
#define TC_BLOCK_CIPHER_INTERNAL_H_
#include <tiny_crypto/common.h>
#include "internal.h"
#include "counter_internal.h"

/* Largest block the shared code handles (AES). */
enum { TC_BLOCK_MAX = 16 };

/* One block cipher bound to its key schedule. encrypt and decrypt transform
 * one block of block_size bytes in place and may leave it modified when they
 * fail. decrypt is NULL where no caller needs the inverse cipher, so a
 * forward-only mode does not link it. key is borrowed and outlives every call. */
typedef struct {
  size_t block_size;
  const void* key;
  TC_status (*encrypt)(const void* key, uint8_t* block);
  TC_status (*decrypt)(const void* key, uint8_t* block);
} tc_block_cipher;

/*
 * Argument rule for every AES and DES mode and MAC entry: a context, a span
 * that has storage unless empty, a length that is a multiple of alignment,
 * and a span disjoint from the context. A span inside the context would
 * change round keys, the feedback register or MAC state while the operation
 * reads them, and set_iv would copy between overlapping ranges. length is in
 * bytes. Callers check the context state after this succeeds.
 */
static inline int tc_block_mode_args(const void* ctx, size_t ctx_size, const void* span,
                                     size_t length, size_t alignment)
{
  return ctx != NULL && tc_internal_span_valid(span, length) && length % alignment == 0 &&
         tc_internal_ranges_disjoint(ctx, ctx_size, span, length);
}

/* Shared modes, built when an AES or DES mode that uses them is enabled. The
 * mode gates apply even when the family is disabled, because direct-source
 * builds compile every translation unit. */
#define TC_BLOCK_NEED_CBC_ENCRYPT                                                                  \
  (TC_AES_ENABLE_CBC_ENCRYPT || TC_AES_DYNAMIC_CBC_ENCRYPT_MASK || TC_PIV_SM_CORE ||               \
   TC_DES_PUBLIC_CBC_ENCRYPT || TC_AES_CBC_ENCRYPT_MASK || TC_DES_BINDING_CBC_ENCRYPT_MASK ||      \
   TC_ENABLE_OSDP_SC || TC_SCP01_ENABLE_HOST || TC_SCP_ENABLE_02)
#define TC_BLOCK_NEED_CBC_DECRYPT                                                                  \
  (TC_AES_ENABLE_CBC_DECRYPT || TC_AES_DYNAMIC_CBC_DECRYPT_MASK || TC_PIV_SM_CORE ||               \
   TC_DES_PUBLIC_CBC_DECRYPT || TC_AES_CBC_DECRYPT_MASK || TC_DES_BINDING_CBC_DECRYPT_MASK ||      \
   TC_ENABLE_OSDP_SC || TC_SCP01_ENABLE_CARD || TC_SCP02_ENABLE_CARD)
#define TC_BLOCK_NEED_CTR                                                                          \
  (TC_AES_ENABLE_CTR || TC_DES_ENABLE_CTR || TC_AES_CTR_MASK || TC_DES_BINDING_MASK(CTR))
#define TC_BLOCK_NEED_OFB                                                                          \
  (TC_AES_ENABLE_OFB || TC_DES_ENABLE_OFB || TC_AES_OFB_MASK || TC_DES_BINDING_MASK(OFB))

/*
 * NIST SP 800-38A modes over a descriptor. buf is transformed in place and
 * must be disjoint from the cipher key and the mode state. Callers validate
 * the arguments and the mode state first, so the cores fail only when the
 * cipher fails. That failure wipes buf, and for CBC also iv, so neither
 * partial output nor a broken chaining value survives. The caller then
 * clears its context.
 */
static inline int tc_block_stream_args(const void* state, size_t size, TC_bytes schedule,
                                       TC_buffer payload, size_t alignment)
{
  return tc_block_mode_args(state, size, schedule.data, schedule.length, 1) &&
         tc_block_mode_args(state, size, payload.data, payload.capacity, alignment) &&
         tc_internal_ranges_disjoint(schedule.data, schedule.length, payload.data,
                                     payload.capacity);
}

#if TC_BLOCK_NEED_CBC_ENCRYPT || TC_BLOCK_NEED_CBC_DECRYPT
typedef TC_status (*tc_block_cbc_fn)(const tc_block_cipher*, uint8_t*, uint8_t*, size_t);

static inline TC_status tc_block_binding_cbc(const tc_block_cipher* cipher, tc_block_cbc_fn mode,
                                             uint8_t* iv, uint8_t* active, TC_buffer payload)
{
  if (*active != 1)
    return TC_RESULT_ARGUMENT;
  const TC_status result = mode(cipher, iv, payload.data, payload.capacity);
  if (result != TC_OK)
    *active = 0;
  return result;
}
#endif

#if TC_BLOCK_NEED_CTR || TC_BLOCK_NEED_OFB
static inline TC_status tc_block_binding_stream_result(TC_status result, void* storage, size_t size,
                                                       uint8_t* used)
{
  if (result != TC_OK) {
    TC_secure_zero(storage, size);
    *used = UINT8_MAX;
  }
  return result;
}
#endif

/* Section 6.2. length is a multiple of block_size. iv holds the chaining
 * value and is advanced to the last ciphertext block. Decryption needs the
 * descriptor's decrypt hook. */
#if TC_BLOCK_NEED_CBC_ENCRYPT
TC_status tc_block_cbc_encrypt(const tc_block_cipher* cipher, uint8_t* iv, uint8_t* buf,
                               size_t length);
#endif
#if TC_BLOCK_NEED_CBC_DECRYPT
TC_status tc_block_cbc_decrypt(const tc_block_cipher* cipher, uint8_t* iv, uint8_t* buf,
                               size_t length);
#endif

#if TC_BLOCK_NEED_CTR
/* Section 6.5 stream state. counter is the big-endian counter block for the
 * next keystream block, keystream the current block, used the keystream bytes
 * already consumed (block_size when none remain), and exhausted is set once
 * the counter wrapped. */
typedef struct {
  uint8_t* counter;
  uint8_t* keystream;
  uint8_t* used;
  uint8_t* exhausted;
} tc_block_ctr_state;

/* Reject malformed state before checking whether the counter has enough
 * blocks. A valid state accepts an empty request, even after exhaustion. */
static inline TC_status tc_block_ctr_check(const tc_block_ctr_state* state, size_t block_size,
                                           size_t length)
{
  if (*state->used > block_size || *state->exhausted > 1)
    return TC_RESULT_ARGUMENT;
  const size_t blocks = tc_internal_counter_blocks_needed(length, block_size, *state->used);
  return length == 0 || tc_internal_counter_has_blocks(state->counter, block_size, blocks,
                                                       *state->exhausted)
             ? TC_OK
             : TC_RESULT_LIMIT;
}

/* The request must satisfy tc_block_ctr_check. */
TC_status tc_block_ctr_crypt(const tc_block_cipher* cipher, const tc_block_ctr_state* state,
                             uint8_t* buf, size_t length);

static inline TC_status tc_block_binding_ctr(const tc_block_cipher* cipher,
                                             const tc_block_ctr_state* state, void* storage,
                                             size_t size, TC_buffer payload)
{
  const TC_status checked = tc_block_ctr_check(state, cipher->block_size, payload.capacity);
  if (checked != TC_OK)
    return checked;
  const TC_status result = tc_block_ctr_crypt(cipher, state, payload.data, payload.capacity);
  return tc_block_binding_stream_result(result, storage, size, state->used);
}
#endif

#if TC_BLOCK_NEED_OFB
/* Section 6.4. feedback holds the current output block and used counts its
 * consumed bytes, at most block_size (block_size when none remain). */
TC_status tc_block_ofb_crypt(const tc_block_cipher* cipher, uint8_t* feedback, uint8_t* used,
                             uint8_t* buf, size_t length);

static inline TC_status tc_block_binding_ofb(const tc_block_cipher* cipher, uint8_t* feedback,
                                             uint8_t* used, void* storage, size_t size,
                                             TC_buffer payload)
{
  if (*used > cipher->block_size)
    return TC_RESULT_ARGUMENT;
  const TC_status result =
      tc_block_ofb_crypt(cipher, feedback, used, payload.data, payload.capacity);
  return tc_block_binding_stream_result(result, storage, size, used);
}
#endif

#endif
