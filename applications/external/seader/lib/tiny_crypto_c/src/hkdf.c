/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * RFC 5869 HKDF over the shared HMAC core. */
#include <tiny_crypto/hkdf.h>

#if TC_ENABLE_HKDF
#include <string.h>
#include "hash_core_internal.h"
#include "internal.h"

/* Inputs of one HKDF call. Every span is validated once by hkdf_arguments. */
typedef struct {
  TC_bytes salt;
  const TC_bytes* ikm;
  size_t ikm_count;
  TC_bytes info;
} hkdf_inputs;

#if TC_HKDF_HAS_EXPAND
static int hkdf_output_length_ok(size_t hash_len, size_t output_len)
{
  return output_len != 0 && output_len <= 255u * hash_len;
}

#endif

/* Every input span is valid and disjoint from output. */
static int hkdf_arguments(const hkdf_inputs* in, const uint8_t* output, size_t output_len)
{
  return output && tc_internal_parts_valid(&in->salt, 1, output, output_len) &&
         tc_internal_parts_valid(&in->info, 1, output, output_len) &&
         tc_internal_parts_valid(in->ikm, in->ikm_count, output, output_len);
}

#if TC_HKDF_HAS_EXTRACT
/* PRK = HMAC(salt, IKM parts). A salt shorter than the block pads with
 * zeros, so an empty salt gives RFC 5869's zero salt. */
static TC_status hkdf_extract(const tc_hash_algorithm_info* hash, void* context,
                              const hkdf_inputs* in, uint8_t* prk)
{
  return tc_hmac_core_parts(hash, context, in->salt.data, in->salt.length, in->ikm, in->ikm_count,
                            prk);
}

#endif

#if TC_HKDF_HAS_EXPAND
/* Caller-owned HMAC storage for one expansion. context holds one HMAC
 * context, keyed its snapshot of keyed_len bytes after keying with the PRK,
 * and previous one digest of hash_len bytes. */
typedef struct {
  uint8_t* keyed;
  size_t keyed_len;
  void* context;
  uint8_t* previous;
  size_t hash_len;
} hkdf_state;

/* T(i) = HMAC(PRK, T(i-1) || info || i). Output = T(1) || T(2) || ...
 * PRK is keyed once into keyed, and each block continues from it. Exactly
 * output.capacity bytes are written. */
static TC_status hkdf_expand(const tc_hash_algorithm_info* hash, const hkdf_state* state,
                             TC_bytes prk, TC_bytes info, TC_buffer output)
{
  const size_t hash_len = state->hash_len;
  uint8_t* previous = state->previous;
  TC_status status = tc_hmac_core_init(hash, state->context, prk.data, prk.length);
  size_t offset = 0;
  uint8_t counter = 1;
  if (status == TC_OK)
    tc_hmac_core_save(hash, state->context, state->keyed);
  while (status == TC_OK && offset < output.capacity) {
    const TC_bytes parts[] = {{previous, offset ? hash_len : 0}, info, {&counter, 1}};
    status = tc_hmac_core_resume_parts(hash, state->keyed, state->context, parts, 3, previous);
    const size_t remaining = output.capacity - offset;
    const size_t take = remaining < hash_len ? remaining : hash_len;
    if (status == TC_OK)
      memcpy(output.data + offset, previous, take);
    offset += take;
    ++counter;
  }
  tc_hmac_core_clear(hash, state->context);
  TC_secure_zero(state->keyed, state->keyed_len);
  TC_secure_zero(previous, hash_len);
  if (status != TC_OK)
    TC_secure_zero(output.data, output.capacity);
  return status;
}

#endif

#define TC_HKDF_DEFINE_EXTRACT(N, DIGESTLEN)                                                       \
  TC_status TC_HKDF_SHA##N##_extract(TC_bytes salt, const TC_bytes* ikm, size_t ikm_count,         \
                                     uint8_t prk[DIGESTLEN])                                       \
  {                                                                                                \
    const hkdf_inputs in = {salt, ikm, ikm_count, {NULL, 0}};                                      \
    struct TC_HMAC_SHA##N##_ctx ctx;                                                               \
    if (!hkdf_arguments(&in, prk, DIGESTLEN))                                                      \
      return TC_ERROR;                                                                             \
    const TC_status status = hkdf_extract(&tc_sha##N##_info, &ctx, &in, prk);                      \
    if (status != TC_OK)                                                                           \
      TC_secure_zero(prk, DIGESTLEN);                                                              \
    return status;                                                                                 \
  }

#define TC_HKDF_DEFINE_EXPAND(N, DIGESTLEN)                                                        \
  TC_status TC_HKDF_SHA##N##_expand(TC_bytes prk, TC_bytes info, TC_buffer output)                 \
  {                                                                                                \
    const hkdf_inputs in = {prk, NULL, 0, info};                                                   \
    struct TC_HMAC_SHA##N##_ctx ctx;                                                               \
    uint8_t keyed[2 * sizeof ctx.outer_state], previous[DIGESTLEN];                                \
    const hkdf_state state = {keyed, sizeof keyed, &ctx, previous, DIGESTLEN};                     \
    if (!prk.data || prk.length < DIGESTLEN ||                                                     \
        !hkdf_output_length_ok(DIGESTLEN, output.capacity) ||                                      \
        !hkdf_arguments(&in, output.data, output.capacity))                                        \
      return TC_ERROR;                                                                             \
    return hkdf_expand(&tc_sha##N##_info, &state, prk, info, output);                              \
  }

#define TC_HKDF_DEFINE_DERIVE(N, DIGESTLEN)                                                          \
  TC_status TC_HKDF_SHA##N##_derive(TC_bytes salt, const TC_bytes* ikm, size_t ikm_count,            \
                                    TC_bytes info, TC_buffer output)                                 \
  {                                                                                                  \
    const hkdf_inputs in = {salt, ikm, ikm_count, info};                                             \
    struct TC_HMAC_SHA##N##_ctx ctx;                                                                 \
    uint8_t keyed[2 * sizeof ctx.outer_state], scratch[DIGESTLEN];                                   \
    const hkdf_state state = {keyed, sizeof keyed, &ctx, scratch, DIGESTLEN};                        \
    if (!hkdf_output_length_ok(DIGESTLEN, output.capacity) ||                                        \
        !hkdf_arguments(&in, output.data, output.capacity))                                          \
      return TC_ERROR;                                                                               \
    /* Extract reads every input before expand writes output. Scratch holds                        \
     * PRK until expand keys HMAC, then holds the previous T(i) block. */ \
    TC_status status = hkdf_extract(&tc_sha##N##_info, &ctx, &in, scratch);                          \
    if (status == TC_OK)                                                                             \
      status = hkdf_expand(&tc_sha##N##_info, &state, (TC_bytes){scratch, sizeof scratch}, info,     \
                           output);                                                                  \
    else                                                                                             \
      TC_secure_zero(output.data, output.capacity);                                                  \
    TC_secure_zero(scratch, sizeof scratch);                                                         \
    return status;                                                                                   \
  }

#if TC_HKDF_CAN_EXTRACT(SHA1)
TC_HKDF_DEFINE_EXTRACT(1, TC_SHA1_DIGESTLEN)
#endif
#if TC_HKDF_CAN_EXPAND(SHA1)
TC_HKDF_DEFINE_EXPAND(1, TC_SHA1_DIGESTLEN)
#endif
#if TC_HKDF_CAN_DERIVE(SHA1)
TC_HKDF_DEFINE_DERIVE(1, TC_SHA1_DIGESTLEN)
#endif
#if TC_HKDF_CAN_EXTRACT(SHA224)
TC_HKDF_DEFINE_EXTRACT(224, TC_SHA224_DIGESTLEN)
#endif
#if TC_HKDF_CAN_EXPAND(SHA224)
TC_HKDF_DEFINE_EXPAND(224, TC_SHA224_DIGESTLEN)
#endif
#if TC_HKDF_CAN_DERIVE(SHA224)
TC_HKDF_DEFINE_DERIVE(224, TC_SHA224_DIGESTLEN)
#endif
#if TC_HKDF_CAN_EXTRACT(SHA256)
TC_HKDF_DEFINE_EXTRACT(256, TC_SHA256_DIGESTLEN)
#endif
#if TC_HKDF_CAN_EXPAND(SHA256)
TC_HKDF_DEFINE_EXPAND(256, TC_SHA256_DIGESTLEN)
#endif
#if TC_HKDF_CAN_DERIVE(SHA256)
TC_HKDF_DEFINE_DERIVE(256, TC_SHA256_DIGESTLEN)
#endif
#if TC_HKDF_CAN_EXTRACT(SHA384)
TC_HKDF_DEFINE_EXTRACT(384, TC_SHA384_DIGESTLEN)
#endif
#if TC_HKDF_CAN_EXPAND(SHA384)
TC_HKDF_DEFINE_EXPAND(384, TC_SHA384_DIGESTLEN)
#endif
#if TC_HKDF_CAN_DERIVE(SHA384)
TC_HKDF_DEFINE_DERIVE(384, TC_SHA384_DIGESTLEN)
#endif
#if TC_HKDF_CAN_EXTRACT(SHA512)
TC_HKDF_DEFINE_EXTRACT(512, TC_SHA512_DIGESTLEN)
#endif
#if TC_HKDF_CAN_EXPAND(SHA512)
TC_HKDF_DEFINE_EXPAND(512, TC_SHA512_DIGESTLEN)
#endif
#if TC_HKDF_CAN_DERIVE(SHA512)
TC_HKDF_DEFINE_DERIVE(512, TC_SHA512_DIGESTLEN)
#endif

#undef TC_HKDF_DEFINE_EXTRACT
#undef TC_HKDF_DEFINE_EXPAND
#undef TC_HKDF_DEFINE_DERIVE
#endif /* TC_ENABLE_HKDF */
