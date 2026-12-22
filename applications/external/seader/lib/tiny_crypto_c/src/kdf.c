/*
 * SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * NIST SP 800-108r1 KBKDF for tiny_crypto_c: counter, feedback and
 * double-pipeline mode over the HMAC and CMAC PRFs compiled into the profile.
 *
 * One generic core drives every mode. A PRF is a tagged, typed descriptor:
 * HMAC PRFs name a hash-core descriptor, and CMAC PRFs name their cipher's
 * CMAC functions. Per-PRF wrappers provide typed context storage with no heap
 * allocation. The MAC reads each block as an ordered list of borrowed segments
 * (counter, chaining value, fixed input), which bounds the stack to one
 * context of the selected MAC, its keyed snapshot, plus two h-byte blocks.
 */

#include <string.h>
#include <tiny_crypto/kdf.h>
#include "internal.h"

#if TC_ENABLE_KDF
#include "hash_core_internal.h"
#if TC_KBKDF_HAVE_AES_CMAC
#include "aes_internal.h"
#endif
#if TC_KBKDF_HAVE_DES_CMAC
#include "des_internal.h"
#endif

#define TC_KDF_HAVE_CMAC (TC_KBKDF_HAVE_AES_CMAC || TC_KBKDF_HAVE_DES_CMAC)

#define TC_KDF_USES_MODE(mode)                                                                     \
  (((TC_AES_CMAC_KDF_MODE_MASK(mode) | TC_DES_CMAC_KDF_MODE_MASK(mode)) != 0) ||                   \
   TC_KBKDF_HMAC_USES_MODE(mode))

#if TC_KDF_HAVE_CMAC
/* final_keep writes the tag and leaves the context keyed and ready for the
 * next message, so a derivation reuses one key schedule without a copy. */
struct tc_kdf_cmac {
  TC_status (*init)(void* ctx, TC_bytes key, unsigned widths);
  TC_status (*update)(void* ctx, const uint8_t* data, size_t len);
  TC_status (*final_keep)(void* ctx, uint8_t* out);
  void (*clear)(void* ctx);
};
#endif

enum tc_kdf_prf_kind { TC_KDF_PRF_HMAC, TC_KDF_PRF_CMAC };

/* Typed wrappers own the matching context storage. The core reads only the
 * selected descriptor arm. */
struct tc_kdf_prf {
  enum tc_kdf_prf_kind kind;
  uint8_t out_len;
#if TC_KDF_HAVE_CMAC
  uint8_t cmac_widths;
#endif
  union {
#if TC_KBKDF_HAVE_HMAC
    const tc_hash_algorithm_info* hash;
#endif
#if TC_KDF_HAVE_CMAC
    const struct tc_kdf_cmac* cmac;
#endif
  } mac;
};

#if TC_KDF_HAVE_CMAC
static inline struct tc_kdf_prf tc_kdf_cmac_prf(const struct tc_kdf_cmac* cmac, uint8_t out_len,
                                                uint8_t widths)
{
  const struct tc_kdf_prf prf = {
      .kind = TC_KDF_PRF_CMAC, .out_len = out_len, .cmac_widths = widths, .mac.cmac = cmac};
  return prf;
}
#endif

/* Key ctx. An HMAC PRF also saves its keyed snapshot into keyed, which a
 * CMAC PRF leaves alone because its context stays keyed across messages. */
static inline TC_status tc_kdf_mac_init(const struct tc_kdf_prf* prf, void* ctx, uint8_t* keyed,
                                        const uint8_t* key, size_t key_len)
{
#if TC_KDF_HAVE_CMAC
  if (prf->kind == TC_KDF_PRF_CMAC) {
    (void)keyed;
    return prf->mac.cmac->init(ctx, (TC_bytes){key, key_len}, prf->cmac_widths);
  }
#endif
#if TC_KBKDF_HAVE_HMAC
  if (tc_hmac_core_init(prf->mac.hash, ctx, key, key_len) != TC_OK)
    return TC_ERROR;
  tc_hmac_core_save(prf->mac.hash, ctx, keyed);
  return TC_OK;
#else
  (void)keyed;
  return TC_ERROR;
#endif
}

/* Make ctx ready for the next message. */
static inline void tc_kdf_mac_restart(const struct tc_kdf_prf* prf, void* ctx, const uint8_t* keyed)
{
#if TC_KDF_HAVE_CMAC
  if (prf->kind == TC_KDF_PRF_CMAC)
    return;
#endif
#if TC_KBKDF_HAVE_HMAC
  tc_hmac_core_restore(prf->mac.hash, ctx, keyed);
#else
  (void)ctx;
  (void)keyed;
#endif
}

static inline TC_status tc_kdf_mac_update(const struct tc_kdf_prf* prf, void* ctx,
                                          const uint8_t* data, size_t len)
{
#if TC_KDF_HAVE_CMAC
  if (prf->kind == TC_KDF_PRF_CMAC)
    return prf->mac.cmac->update(ctx, data, len);
#endif
#if TC_KBKDF_HAVE_HMAC
  return tc_hmac_core_update(prf->mac.hash, ctx, data, len);
#else
  return TC_ERROR;
#endif
}

/* Write the tag. A CMAC context stays keyed. An HMAC context is consumed
 * and restored from its snapshot before the next message. */
static inline TC_status tc_kdf_mac_final(const struct tc_kdf_prf* prf, void* ctx, uint8_t* out)
{
#if TC_KDF_HAVE_CMAC
  if (prf->kind == TC_KDF_PRF_CMAC)
    return prf->mac.cmac->final_keep(ctx, out);
#endif
#if TC_KBKDF_HAVE_HMAC
  return tc_hmac_core_final(prf->mac.hash, ctx, out);
#else
  return TC_ERROR;
#endif
}

static inline void tc_kdf_mac_clear(const struct tc_kdf_prf* prf, void* ctx)
{
#if TC_KDF_HAVE_CMAC
  if (prf->kind == TC_KDF_PRF_CMAC) {
    prf->mac.cmac->clear(ctx);
    return;
  }
#endif
#if TC_KBKDF_HAVE_HMAC
  tc_hmac_core_clear(prf->mac.hash, ctx);
#else
  (void)ctx;
#endif
}

/* Restart the keyed context and feed each segment in order. The HMAC and
 * CMAC PRFs share this one loop through the descriptor, so the HMAC arm does
 * not route through tc_hmac_core_resume_parts. */
static inline TC_status tc_kdf_prf_run(const struct tc_kdf_prf* prf, const uint8_t* keyed,
                                       void* ctx, const TC_bytes* segments, unsigned count,
                                       uint8_t* block)
{
  unsigned i;
  tc_kdf_mac_restart(prf, ctx, keyed);
  for (i = 0; i < count; ++i) {
    if (segments[i].length != 0 &&
        tc_kdf_mac_update(prf, ctx, segments[i].data, segments[i].length) != TC_OK) {
      tc_kdf_mac_clear(prf, ctx);
      return TC_ERROR;
    }
  }
  return tc_kdf_mac_final(prf, ctx, block);
}

/*****************************************************************************/
/* PRF descriptors                                                           */
/*****************************************************************************/

#if TC_KBKDF_HAVE_AES_CMAC
static TC_status tc_kdf_aes_cmac_init(void* ctx, TC_bytes key, unsigned widths)
{
  return tc_aes_cmac_stream_init((struct TC_AES_CMAC_ctx*)ctx, key, widths);
}
static TC_status tc_kdf_aes_cmac_update(void* ctx, const uint8_t* data, size_t len)
{
  return tc_aes_cmac_stream_update((struct TC_AES_CMAC_ctx*)ctx, (TC_bytes){data, len});
}
static TC_status tc_kdf_aes_cmac_final(void* ctx, uint8_t* out)
{
  return tc_aes_cmac_final_keep((struct TC_AES_CMAC_ctx*)ctx, out);
}
static void tc_kdf_aes_cmac_clear(void* ctx)
{
  tc_aes_cmac_stream_clear((struct TC_AES_CMAC_ctx*)ctx);
}
static const struct tc_kdf_cmac tc_kdf_aes_cmac = {tc_kdf_aes_cmac_init, tc_kdf_aes_cmac_update,
                                                   tc_kdf_aes_cmac_final, tc_kdf_aes_cmac_clear};
#endif /* TC_KBKDF_HAVE_AES_CMAC */

#if TC_KBKDF_HAVE_DES_CMAC
static TC_status tc_kdf_des_cmac_init(void* ctx, TC_bytes key, unsigned widths)
{
  return tc_des_cmac_kdf_init((struct TC_DES_CMAC_ctx*)ctx, key, widths);
}
static TC_status tc_kdf_des_cmac_update(void* ctx, const uint8_t* data, size_t len)
{
  return tc_des_cmac_kdf_update((struct TC_DES_CMAC_ctx*)ctx, (TC_bytes){data, len});
}
static TC_status tc_kdf_des_cmac_final(void* ctx, uint8_t* out)
{
  return tc_des_cmac_final_keep((struct TC_DES_CMAC_ctx*)ctx, out);
}
static void tc_kdf_des_cmac_clear(void* ctx)
{
  tc_des_cmac_kdf_clear((struct TC_DES_CMAC_ctx*)ctx);
}
static const struct tc_kdf_cmac tc_kdf_des_cmac = {tc_kdf_des_cmac_init, tc_kdf_des_cmac_update,
                                                   tc_kdf_des_cmac_final, tc_kdf_des_cmac_clear};
#endif /* TC_KBKDF_HAVE_DES_CMAC */

/*****************************************************************************/
/* Shared derivation core                                                    */
/*****************************************************************************/

#define TC_KDF_MODE_COUNTER 0
#define TC_KDF_MODE_FEEDBACK 1
#define TC_KDF_MODE_PIPELINE 2

static int tc_kdf_counter_bits_ok(unsigned bits)
{
  return bits == TC_KBKDF_COUNTER_8 || bits == TC_KBKDF_COUNTER_16 || bits == TC_KBKDF_COUNTER_24 ||
         bits == TC_KBKDF_COUNTER_32;
}

/* Caller-owned PRF storage for one derivation. ctx holds one PRF context and
 * keyed its HMAC snapshot of keyed_size bytes. chain and block hold one PRF
 * output. chain is NULL in counter mode. */
struct tc_kdf_state {
  uint8_t* keyed;
  size_t keyed_size;
  void* ctx;
  uint8_t* chain;
  uint8_t* block;
};

static int tc_kdf_inputs_valid(TC_bytes key, TC_bytes first, TC_bytes fixed, TC_buffer output)
{
  if (!key.data || !key.length || !output.data || !output.capacity ||
      !tc_internal_span_valid(first.data, first.length) ||
      !tc_internal_span_valid(fixed.data, fixed.length))
    return 0;
  /* Later PRF blocks reread the inputs after writing output bytes. */
  return tc_internal_ranges_disjoint(output.data, output.capacity, key.data, key.length) &&
         tc_internal_ranges_disjoint(output.data, output.capacity, first.data, first.length) &&
         tc_internal_ranges_disjoint(output.data, output.capacity, fixed.data, fixed.length);
}

struct tc_kdf_input {
  TC_bytes segments[3];
  uint8_t counter[4];
  uint8_t counter_length;
  uint8_t first_slot;
};

/* SP 800-108r1 sections 4.1-4.3. Establish segment order once, before output
 * can overwrite params. The first non-counter segment holds the prefix in
 * counter mode, the IV in feedback mode and A(0) in double-pipeline mode. */
static TC_status tc_kdf_prepare_input(struct tc_kdf_input* input, int counter_mode,
                                      const struct TC_KBKDF_params* params, TC_bytes first,
                                      TC_bytes fixed, size_t blocks)
{
#if SIZE_MAX > UINT32_MAX
  if (blocks > UINT32_MAX)
    return TC_ERROR;
#endif
  unsigned slot = 2;
  input->counter_length = 0;
  if (counter_mode || params->use_counter) {
    const unsigned bits = params->counter_bits;
    /* Keep the shift 32-bit on targets with a 16-bit unsigned int. */
    if (!tc_kdf_counter_bits_ok(bits) || (bits < 32 && blocks > (((uint32_t)1u << bits) - 1u)))
      return TC_ERROR;
    input->counter_length = (uint8_t)(bits / 8u);
    if (counter_mode || params->counter_location == TC_KBKDF_CTR_AFTER_ITER)
      slot = 1;
    else if (params->counter_location == TC_KBKDF_CTR_BEFORE_ITER)
      slot = 0;
    else if (params->counter_location != TC_KBKDF_CTR_AFTER_FIXED)
      return TC_ERROR;
  }
  /* The PRF ignores the trailing empty segment when the counter is absent. */
  input->first_slot = slot == 0 ? 1 : 0;
  input->segments[input->first_slot] = first;
  input->segments[slot == 2 ? 1 : 2] = fixed;
  input->segments[slot] = (TC_bytes){input->counter, input->counter_length};
  return TC_OK;
}

static TC_status tc_kdf_derive(const struct tc_kdf_prf* prf, int mode, TC_bytes kdk,
                               const struct TC_KBKDF_params* params, TC_bytes input1,
                               TC_bytes input2, TC_buffer output, const struct tc_kdf_state* state)
{
  const int counter = TC_KDF_USES_MODE(COUNTER) && mode == TC_KDF_MODE_COUNTER;
  const int feedback = TC_KDF_USES_MODE(FEEDBACK) && mode == TC_KDF_MODE_FEEDBACK;
  const int pipeline = TC_KDF_USES_MODE(PIPELINE) && mode == TC_KDF_MODE_PIPELINE;
  if (!params || !tc_kdf_inputs_valid(kdk, input1, input2, output))
    return TC_ERROR;
  const size_t h = prf->out_len;
  const size_t blocks = output.capacity / h + (output.capacity % h != 0);
  struct tc_kdf_input input;
  if (tc_kdf_prepare_input(&input, counter, params, pipeline ? input2 : input1, input2, blocks) !=
      TC_OK)
    return TC_ERROR;
  if (tc_kdf_mac_init(prf, state->ctx, state->keyed, kdk.data, kdk.length) != TC_OK)
    return TC_ERROR;

  TC_bytes* first = &input.segments[input.first_slot];
  TC_status status = TC_ERROR;
  size_t pos = 0;
  for (uint32_t index = 1; pos < output.capacity; ++index) {
    for (unsigned k = 0; k < input.counter_length; ++k)
      input.counter[k] = (uint8_t)(index >> (8u * (input.counter_length - 1u - k)));

    if (pipeline) {
      /* A(i) = PRF(KDK, A(i-1)), with the fixed input as A(0). */
      if (tc_kdf_prf_run(prf, state->keyed, state->ctx, first, 1, state->chain) != TC_OK)
        goto cleanup;
      *first = (TC_bytes){state->chain, h};
    }
    if (tc_kdf_prf_run(prf, state->keyed, state->ctx, input.segments, 3, state->block) != TC_OK)
      goto cleanup;
    if (feedback) {
      memcpy(state->chain, state->block, h);
      *first = (TC_bytes){state->chain, h};
    }

    const size_t remaining = output.capacity - pos;
    const size_t take = remaining < h ? remaining : h;
    memcpy(output.data + pos, state->block, take);
    pos += take;
  }
  status = TC_OK;
cleanup:
  tc_kdf_mac_clear(prf, state->ctx);
  TC_secure_zero(state->keyed, state->keyed_size);
  if (status != TC_OK)
    TC_secure_zero(output.data, output.capacity);
  if (state->chain)
    TC_secure_zero(state->chain, h);
  TC_secure_zero(state->block, h);
  return status;
}

/*****************************************************************************/
/* Public per-PRF entry points                                               */
/*****************************************************************************/

/* Keep PRF storage local to each call. CMAC needs no HMAC snapshot. */
#define TC_KDF_STORAGE(CTX, PRF, KEYED, DIGESTLEN, CHAIN)                                          \
  CTX ctx;                                                                                         \
  const struct tc_kdf_prf prf = PRF;                                                               \
  uint8_t keyed[KEYED], block[DIGESTLEN];                                                          \
  const struct tc_kdf_state state = {keyed, sizeof keyed, &ctx, CHAIN, block}

#define TC_KDF_DEFINE_COUNTER(NAME, PRF, CTX, KEYED, DIGESTLEN)                                    \
  TC_status TC_KBKDF_##NAME##_counter(TC_bytes key, const struct TC_KBKDF_params* params,          \
                                      TC_bytes before, TC_bytes after, TC_buffer out)              \
  {                                                                                                \
    TC_KDF_STORAGE(CTX, PRF, KEYED, DIGESTLEN, NULL);                                              \
    return tc_kdf_derive(&prf, TC_KDF_MODE_COUNTER, key, params, before, after, out, &state);      \
  }

#define TC_KDF_DEFINE_FEEDBACK(NAME, PRF, CTX, KEYED, DIGESTLEN)                                   \
  TC_status TC_KBKDF_##NAME##_feedback(TC_bytes key, const struct TC_KBKDF_params* params,         \
                                       TC_bytes iv, TC_bytes fixed, TC_buffer out)                 \
  {                                                                                                \
    uint8_t chain[DIGESTLEN];                                                                      \
    TC_KDF_STORAGE(CTX, PRF, KEYED, DIGESTLEN, chain);                                             \
    return tc_kdf_derive(&prf, TC_KDF_MODE_FEEDBACK, key, params, iv, fixed, out, &state);         \
  }

#define TC_KDF_DEFINE_PIPELINE(NAME, PRF, CTX, KEYED, DIGESTLEN)                                   \
  TC_status TC_KBKDF_##NAME##_pipeline(TC_bytes key, const struct TC_KBKDF_params* params,         \
                                       TC_bytes fixed, TC_buffer out)                              \
  {                                                                                                \
    uint8_t chain[DIGESTLEN];                                                                      \
    TC_KDF_STORAGE(CTX, PRF, KEYED, DIGESTLEN, chain);                                             \
    return tc_kdf_derive(&prf, TC_KDF_MODE_PIPELINE, key, params, (TC_bytes){NULL, 0}, fixed, out, \
                         &state);                                                                  \
  }

/* Initialize the known HMAC descriptor in the wrapper's own storage. */
#define TC_KDF_DEFINE_HMAC(MODE, HASH, NAME)                                                       \
  TC_KDF_DEFINE_##MODE(HMAC_##HASH,                                                                \
                       ((struct tc_kdf_prf){.kind = TC_KDF_PRF_HMAC,                               \
                                            .out_len = TC_##HASH##_DIGESTLEN,                      \
                                            .mac.hash = &tc_##NAME##_info}),                       \
                       struct TC_HMAC_##HASH##_ctx,                                                \
                       2 * sizeof(((struct TC_HMAC_##HASH##_ctx*)0)->outer_state),                 \
                       TC_##HASH##_DIGESTLEN)

#if TC_KBKDF_HMAC_MODE(SHA1, COUNTER)
TC_KDF_DEFINE_HMAC(COUNTER, SHA1, sha1)
#endif
#if TC_KBKDF_HMAC_MODE(SHA1, FEEDBACK)
TC_KDF_DEFINE_HMAC(FEEDBACK, SHA1, sha1)
#endif
#if TC_KBKDF_HMAC_MODE(SHA1, PIPELINE)
TC_KDF_DEFINE_HMAC(PIPELINE, SHA1, sha1)
#endif
#if TC_KBKDF_HMAC_MODE(SHA224, COUNTER)
TC_KDF_DEFINE_HMAC(COUNTER, SHA224, sha224)
#endif
#if TC_KBKDF_HMAC_MODE(SHA224, FEEDBACK)
TC_KDF_DEFINE_HMAC(FEEDBACK, SHA224, sha224)
#endif
#if TC_KBKDF_HMAC_MODE(SHA224, PIPELINE)
TC_KDF_DEFINE_HMAC(PIPELINE, SHA224, sha224)
#endif
#if TC_KBKDF_HMAC_MODE(SHA256, COUNTER)
TC_KDF_DEFINE_HMAC(COUNTER, SHA256, sha256)
#endif
#if TC_KBKDF_HMAC_MODE(SHA256, FEEDBACK)
TC_KDF_DEFINE_HMAC(FEEDBACK, SHA256, sha256)
#endif
#if TC_KBKDF_HMAC_MODE(SHA256, PIPELINE)
TC_KDF_DEFINE_HMAC(PIPELINE, SHA256, sha256)
#endif
#if TC_KBKDF_HMAC_MODE(SHA384, COUNTER)
TC_KDF_DEFINE_HMAC(COUNTER, SHA384, sha384)
#endif
#if TC_KBKDF_HMAC_MODE(SHA384, FEEDBACK)
TC_KDF_DEFINE_HMAC(FEEDBACK, SHA384, sha384)
#endif
#if TC_KBKDF_HMAC_MODE(SHA384, PIPELINE)
TC_KDF_DEFINE_HMAC(PIPELINE, SHA384, sha384)
#endif
#if TC_KBKDF_HMAC_MODE(SHA512, COUNTER)
TC_KDF_DEFINE_HMAC(COUNTER, SHA512, sha512)
#endif
#if TC_KBKDF_HMAC_MODE(SHA512, FEEDBACK)
TC_KDF_DEFINE_HMAC(FEEDBACK, SHA512, sha512)
#endif
#if TC_KBKDF_HMAC_MODE(SHA512, PIPELINE)
TC_KDF_DEFINE_HMAC(PIPELINE, SHA512, sha512)
#endif

#define TC_KDF_DEFINE_CMAC(MODE, CIPHER, NAME)                                                     \
  TC_KDF_DEFINE_##MODE(CIPHER##_CMAC,                                                              \
                       tc_kdf_cmac_prf(&tc_kdf_##NAME##_cmac, TC_##CIPHER##_CMAC_TAG_MAX,          \
                                       TC_##CIPHER##_CMAC_KDF_MODE_MASK(MODE)),                    \
                       struct TC_##CIPHER##_CMAC_ctx, 1, TC_##CIPHER##_CMAC_TAG_MAX)

#if TC_AES_CMAC_KDF_MODE_MASK(COUNTER)
TC_KDF_DEFINE_CMAC(COUNTER, AES, aes)
#endif
#if TC_AES_CMAC_KDF_MODE_MASK(FEEDBACK)
TC_KDF_DEFINE_CMAC(FEEDBACK, AES, aes)
#endif
#if TC_AES_CMAC_KDF_MODE_MASK(PIPELINE)
TC_KDF_DEFINE_CMAC(PIPELINE, AES, aes)
#endif
#if TC_DES_CMAC_KDF_MODE_MASK(COUNTER)
TC_KDF_DEFINE_CMAC(COUNTER, DES, des)
#endif
#if TC_DES_CMAC_KDF_MODE_MASK(FEEDBACK)
TC_KDF_DEFINE_CMAC(FEEDBACK, DES, des)
#endif
#if TC_DES_CMAC_KDF_MODE_MASK(PIPELINE)
TC_KDF_DEFINE_CMAC(PIPELINE, DES, des)
#endif

#endif /* TC_ENABLE_KDF */

#if TC_KBKDF_FIXED_INPUT_PUBLIC
TC_status TC_KBKDF_fixed_input(TC_bytes label_span, TC_bytes context_span, size_t out_len,
                               TC_buffer output)
{
  const uint8_t* label = label_span.data;
  const size_t label_len = label_span.length;
  const uint8_t* context = context_span.data;
  const size_t context_len = context_span.length;
  uint8_t* buf = output.data;
  size_t needed;

  if (buf == NULL || !tc_internal_span_valid(label, label_len) ||
      !tc_internal_span_valid(context, context_len))
    return TC_ERROR;
  /* [L]_32 is a bit count, so out_len must stay below 2^29 bytes. */
#if SIZE_MAX > 0x1FFFFFFFu
  if (out_len > 0x1FFFFFFFu)
    return TC_ERROR;
#endif
  if (out_len == 0)
    return TC_ERROR;
  if (label_len > SIZE_MAX - 5u || context_len > SIZE_MAX - 5u - label_len)
    return TC_ERROR;
  needed = TC_KBKDF_FIXED_INPUT_LEN(label_len, context_len);
  if (output.capacity < needed)
    return TC_ERROR;
  if (!tc_internal_ranges_disjoint(buf, needed, label, label_len) ||
      !tc_internal_ranges_disjoint(buf, needed, context, context_len))
    return TC_ERROR;
  for (size_t i = 0; i < label_len; ++i) {
    if (label[i] == 0)
      return TC_ERROR;
  }

  if (label_len != 0)
    memcpy(buf, label, label_len);
  buf[label_len] = 0x00;
  if (context_len != 0)
    memcpy(buf + label_len + 1u, context, context_len);
  tc_internal_store_be32(buf + label_len + 1u + context_len, (uint32_t)out_len << 3);
  return TC_OK;
}
#endif
