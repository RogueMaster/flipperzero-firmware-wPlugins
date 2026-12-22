/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include <tiny_crypto/stream.h>

#if TC_ENABLE_CHACHA20 || TC_ENABLE_SALSA20
#include "internal.h"
#include "little_endian_internal.h"

/* Both ciphers use the same four little-endian words for "expand 32-byte k". */
static const uint32_t sigma[4] = {0x61707865, 0x3320646e, 0x79622d32, 0x6b206574};
enum counter_word { CHACHA_COUNTER = 12, SALSA_COUNTER = 8 };

static inline uint32_t rotate(uint32_t value, unsigned count)
{
  return (value << count) | (value >> (32u - count));
}

static void load_words(uint32_t* words, const uint8_t* data, unsigned count)
{
  for (unsigned i = 0; i < count; ++i)
    words[i] = tc_internal_load_le32(data + 4u * i);
}

static TC_status stream_init(struct TC_stream_state* state, TC_bytes key, TC_bytes nonce,
                             size_t nonce_size)
{
  if (tc_internal_init_input_inside(state, sizeof *state, key.data, key.length) ||
      tc_internal_init_input_inside(state, sizeof *state, nonce.data, nonce.length))
    return TC_ERROR;
  TC_secure_zero(state, sizeof *state);
  if (key.length != 32 || nonce.length != nonce_size ||
      !tc_internal_span_valid(key.data, key.length) ||
      !tc_internal_span_valid(nonce.data, nonce.length))
    return TC_ERROR;
  state->active = 1;
  return TC_OK;
}

/* The counter names the current block, even after its last byte. Count only
 * the increments needed after that block, avoiding length + 63 and max + 1. */
static int stream_fits(const struct TC_stream_state* state, enum counter_word word, size_t bytes)
{
  const size_t available = sizeof state->block - state->position;
  if (bytes <= available)
    return 1;
  const size_t increments = 1 + (bytes - available - 1) / sizeof state->block;
#if TC_ENABLE_SALSA20
  if (word == SALSA_COUNTER) {
    const uint64_t counter = ((uint64_t)state->input[word + 1] << 32) | state->input[word];
    return increments <= UINT64_MAX - counter;
  }
#endif
  return increments <= UINT32_MAX - state->input[word];
}

static TC_status stream_xor(struct TC_stream_state* state, TC_buffer data, enum counter_word word,
                            void (*permute)(uint32_t*))
{
  if (!state || state->active != 1 || state->position > sizeof state->block ||
      !tc_internal_span_valid(data.data, data.capacity) ||
      !tc_internal_ranges_disjoint(state, sizeof *state, data.data, data.capacity))
    return TC_ERROR;
  if (!stream_fits(state, word, data.capacity))
    return TC_RESULT_LIMIT;

  /* Reuse the cached block as round workspace and serialize it in place. */
  uint8_t* stream = (uint8_t*)state->block;
  while (data.capacity) {
    if (state->position == sizeof state->block) {
      /* Only Salsa20 can carry into the high word after the bounds check. */
      if (++state->input[word] == 0)
        ++state->input[word + 1];
      state->position = 0;
    }
    if (state->position == 0) {
      memcpy(state->block, state->input, sizeof state->block);
      permute(state->block);
      for (unsigned i = 0; i < 16; ++i)
        tc_internal_store_le32(stream + 4u * i, state->block[i] + state->input[i]);
    }
    size_t count = sizeof state->block - state->position;
    if (count > data.capacity)
      count = data.capacity;
    for (size_t i = 0; i < count; ++i)
      data.data[i] ^= stream[state->position + i];
    state->position = (uint8_t)(state->position + count);
    data.data += count;
    data.capacity -= count;
  }
  return TC_OK;
}

#if TC_ENABLE_CHACHA20
/* RFC 8439 sections 2.1 and 2.3. Each double round mixes columns then diagonals. */
static void chacha_quarter(uint32_t* a, uint32_t* b, uint32_t* c, uint32_t* d)
{
  *a += *b;
  *d = rotate(*d ^ *a, 16);
  *c += *d;
  *b = rotate(*b ^ *c, 12);
  *a += *b;
  *d = rotate(*d ^ *a, 8);
  *c += *d;
  *b = rotate(*b ^ *c, 7);
}

static void chacha_permute(uint32_t* x)
{
  for (unsigned i = 0; i < 10; ++i) {
    chacha_quarter(&x[0], &x[4], &x[8], &x[12]);
    chacha_quarter(&x[1], &x[5], &x[9], &x[13]);
    chacha_quarter(&x[2], &x[6], &x[10], &x[14]);
    chacha_quarter(&x[3], &x[7], &x[11], &x[15]);
    chacha_quarter(&x[0], &x[5], &x[10], &x[15]);
    chacha_quarter(&x[1], &x[6], &x[11], &x[12]);
    chacha_quarter(&x[2], &x[7], &x[8], &x[13]);
    chacha_quarter(&x[3], &x[4], &x[9], &x[14]);
  }
}

TC_status TC_ChaCha20_init(struct TC_ChaCha20_ctx* ctx, TC_bytes key, TC_bytes nonce,
                           uint32_t counter)
{
  if (!ctx || stream_init(&ctx->state, key, nonce, 12) != TC_OK)
    return TC_ERROR;
  uint32_t* x = ctx->state.input;
  memcpy(x, sigma, sizeof sigma);
  load_words(x + 4, key.data, 8);
  x[CHACHA_COUNTER] = counter;
  load_words(x + 13, nonce.data, 3);
  return TC_OK;
}

TC_status TC_ChaCha20_xor(struct TC_ChaCha20_ctx* ctx, TC_buffer data)
{
  return stream_xor(ctx ? &ctx->state : NULL, data, CHACHA_COUNTER, chacha_permute);
}

void TC_ChaCha20_ctx_clear(struct TC_ChaCha20_ctx* ctx)
{
  TC_secure_zero(ctx, sizeof *ctx);
}
#endif

#if TC_ENABLE_SALSA20
/* Salsa20 specification sections 3-6. Columns and rows start on the diagonal. */
static void salsa_quarter(uint32_t* a, uint32_t* b, uint32_t* c, uint32_t* d)
{
  *b ^= rotate(*a + *d, 7);
  *c ^= rotate(*b + *a, 9);
  *d ^= rotate(*c + *b, 13);
  *a ^= rotate(*d + *c, 18);
}

static void salsa_permute(uint32_t* x)
{
  for (unsigned i = 0; i < 10; ++i) {
    salsa_quarter(&x[0], &x[4], &x[8], &x[12]);
    salsa_quarter(&x[5], &x[9], &x[13], &x[1]);
    salsa_quarter(&x[10], &x[14], &x[2], &x[6]);
    salsa_quarter(&x[15], &x[3], &x[7], &x[11]);
    salsa_quarter(&x[0], &x[1], &x[2], &x[3]);
    salsa_quarter(&x[5], &x[6], &x[7], &x[4]);
    salsa_quarter(&x[10], &x[11], &x[8], &x[9]);
    salsa_quarter(&x[15], &x[12], &x[13], &x[14]);
  }
}

TC_status TC_Salsa20_init(struct TC_Salsa20_ctx* ctx, TC_bytes key, TC_bytes nonce,
                          uint64_t counter)
{
  if (!ctx || stream_init(&ctx->state, key, nonce, 8) != TC_OK)
    return TC_ERROR;
  /* Salsa20 specification sections 9 and 10, 32-byte expansion. */
  uint32_t* x = ctx->state.input;
  for (unsigned i = 0; i < 4; ++i)
    x[5 * i] = sigma[i];
  load_words(x + 1, key.data, 4);
  load_words(x + 6, nonce.data, 2);
  x[SALSA_COUNTER] = (uint32_t)counter;
  x[SALSA_COUNTER + 1] = (uint32_t)(counter >> 32);
  load_words(x + 11, key.data + 16, 4);
  return TC_OK;
}

TC_status TC_Salsa20_xor(struct TC_Salsa20_ctx* ctx, TC_buffer data)
{
  return stream_xor(ctx ? &ctx->state : NULL, data, SALSA_COUNTER, salsa_permute);
}

void TC_Salsa20_ctx_clear(struct TC_Salsa20_ctx* ctx)
{
  TC_secure_zero(ctx, sizeof *ctx);
}
#endif
#endif
