/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include <tiny_crypto/pbkdf2.h>

#if TC_ENABLE_PBKDF2
#include <string.h>
#include <tiny_crypto/hash.h>
#include "hash_core_internal.h"
#include "internal.h"

/* The typed entry point sizes each scratch region for its own hash. SHA-224
 * and SHA-384 need the full chaining state even though their tags truncate it. */
typedef struct {
  void* context;
  uint8_t* keyed;
  size_t keyed_len;
  uint8_t* u;
  size_t digest_len;
} pbkdf2_state;

static TC_status pbkdf2_derive(const tc_hash_algorithm_info* hash, const pbkdf2_state* state,
                               TC_bytes password, TC_bytes salt, uint32_t iterations,
                               uint32_t max_hmac_calls, TC_buffer output)
{
  const TC_bytes inputs[] = {password, salt};
  const TC_bytes destination = {output.data, output.capacity};
  const size_t digest_len = state->digest_len;
  if (!iterations || !output.capacity || !tc_internal_writes_disjoint(&destination, 1, inputs, 2))
    return TC_ERROR;
#if SIZE_MAX > UINT32_MAX
  /* RFC 8018 section 5.2 limits the one-based block index to four octets. */
  if (output.capacity > (size_t)UINT32_MAX * digest_len)
    return TC_ERROR;
#endif

  /* RFC 8018 section 5.2 charges the full iteration count for a partial
   * last block. Divide the limit first so the product cannot overflow. */
  const size_t blocks = 1 + (output.capacity - 1) / digest_len;
  if (blocks > max_hmac_calls / iterations)
    return TC_RESULT_LIMIT;

  TC_status status = tc_hmac_core_init(hash, state->context, password.data, password.length);
  if (status == TC_OK)
    tc_hmac_core_save(hash, state->context, state->keyed);

  uint32_t block = 0;
  size_t offset = 0;
  while (status == TC_OK && offset < output.capacity) {
    uint8_t counter[4];
    const TC_bytes first[] = {salt, {counter, sizeof counter}};
    const TC_bytes previous = {state->u, digest_len};
    const size_t remaining = output.capacity - offset;
    const size_t take = remaining < digest_len ? remaining : digest_len;

    /* U1 covers the salt and block index. Accumulate only the requested
     * prefix in the destination, retaining the full U for the next HMAC. */
    tc_internal_store_be32(counter, ++block);
    status = tc_hmac_core_resume_parts(hash, state->keyed, state->context, first, 2, state->u);
    if (status != TC_OK)
      break;
    memcpy(output.data + offset, state->u, take);
    for (uint32_t round = 1; round < iterations; ++round) {
      status =
          tc_hmac_core_resume_parts(hash, state->keyed, state->context, &previous, 1, state->u);
      if (status != TC_OK)
        break;
      tc_internal_xor(output.data + offset, state->u, take);
    }
    offset += take;
  }
  tc_hmac_core_clear(hash, state->context);
  TC_secure_zero(state->keyed, state->keyed_len);
  TC_secure_zero(state->u, digest_len);
  if (status != TC_OK)
    TC_secure_zero(output.data, output.capacity);
  return status;
}

#define TC_PBKDF2_DEFINE(N)                                                                        \
  TC_status TC_PBKDF2_HMAC_SHA##N##_derive_bounded(TC_bytes password, TC_bytes salt,               \
                                                   uint32_t iterations, uint32_t max_hmac_calls,   \
                                                   TC_buffer output)                               \
  {                                                                                                \
    struct TC_HMAC_SHA##N##_ctx ctx;                                                               \
    uint8_t keyed[2 * sizeof ctx.outer_state], u[TC_SHA##N##_DIGESTLEN];                           \
    const pbkdf2_state state = {&ctx, keyed, sizeof keyed, u, sizeof u};                           \
    return pbkdf2_derive(&tc_sha##N##_info, &state, password, salt, iterations, max_hmac_calls,    \
                         output);                                                                  \
  }

#if TC_ENABLE_SHA1
TC_PBKDF2_DEFINE(1)
#endif
#if TC_ENABLE_SHA224
TC_PBKDF2_DEFINE(224)
#endif
#if TC_ENABLE_SHA256
TC_PBKDF2_DEFINE(256)
#endif
#if TC_ENABLE_SHA384
TC_PBKDF2_DEFINE(384)
#endif
#if TC_ENABLE_SHA512
TC_PBKDF2_DEFINE(512)
#endif
#undef TC_PBKDF2_DEFINE
#endif /* TC_ENABLE_PBKDF2 */
