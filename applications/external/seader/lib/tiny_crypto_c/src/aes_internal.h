/* SPDX-License-Identifier: GPL-2.0-or-later
 * Private AES interface. Only the block cipher crosses translation units. */
#ifndef TC_AES_INTERNAL_H
#define TC_AES_INTERNAL_H
#include <tiny_crypto/aes.h>
#if TC_AES_ENABLE_DYNAMIC
#include <tiny_crypto/aes_dynamic.h>
#endif
#include "block_cipher_internal.h"
#include "internal.h"

#if TC_ENABLE_AES && TC_AES_CAVP
/* AESAVS test only. Encrypt exactly TC_AES_BLOCKLEN bytes in place.
 * An invalid block or key setup failure returns TC_ERROR before writing. */
TC_status TC_AES_CAVP_encrypt_block(TC_bytes key, TC_buffer block);

/* AESAVS test only. Decrypt exactly TC_AES_BLOCKLEN bytes in place.
 * An invalid block or key setup failure returns TC_ERROR before writing. */
TC_status TC_AES_CAVP_decrypt_block(TC_bytes key, TC_buffer block);
#endif

/* FIPS 197-upd1 Table 3. The caller validates the key width first. */
static inline uint8_t tc_aes_round_count(size_t key_bytes)
{
  return (uint8_t)(key_bytes / 4 + 6);
}

#if TC_AES_ENABLE_DYNAMIC
static inline int tc_aes_dynamic_key_valid(const TC_AES_dynamic_key* ctx, unsigned widths)
{
  return ctx && ctx->active == 1 &&
         (((widths & 1) && ctx->rounds == 10) || ((widths & 2) && ctx->rounds == 12) ||
          ((widths & 4) && ctx->rounds == 14));
}
#if TC_PIV_SM_CORE
#define TC_AES_DYNAMIC_INTERNAL
#else
#define TC_AES_DYNAMIC_INTERNAL static
#endif
void tc_aes_dynamic_key_clear(TC_AES_dynamic_key* ctx);
TC_status tc_aes_dynamic_key_init(TC_AES_dynamic_key* ctx, TC_bytes key, unsigned widths);
#if TC_PIV_SM_CORE
TC_status tc_aes_dynamic_encrypt(const TC_AES_dynamic_key* ctx, TC_buffer block, unsigned widths);
TC_status tc_aes_dynamic_decrypt(const TC_AES_dynamic_key* ctx, TC_buffer block, unsigned widths);
TC_status tc_aes_dynamic_cbc_encrypt(const TC_AES_dynamic_key* ctx, TC_buffer iv, TC_buffer buffer,
                                     unsigned widths);
TC_status tc_aes_dynamic_cbc_decrypt(const TC_AES_dynamic_key* ctx, TC_buffer iv, TC_buffer buffer,
                                     unsigned widths);
TC_status tc_aes_dynamic_cmac_init(TC_AES_dynamic_CMAC* ctx, TC_bytes key, unsigned widths);
TC_status tc_aes_dynamic_cmac_update(TC_AES_dynamic_CMAC* ctx, TC_bytes data, unsigned widths);
TC_status tc_aes_dynamic_cmac_final(TC_AES_dynamic_CMAC* ctx, TC_buffer tag, unsigned widths);
void tc_aes_dynamic_cmac_clear(TC_AES_dynamic_CMAC* ctx);
#endif
#endif

#if TC_AES_CMAC_KDF
/* Private CMAC stream entry points used by the fixed-width KBKDF PRF. */
TC_status tc_aes_cmac_stream_init(struct TC_AES_CMAC_ctx* ctx, TC_bytes key, unsigned widths);
TC_status tc_aes_cmac_stream_update(struct TC_AES_CMAC_ctx* ctx, TC_bytes data);
void tc_aes_cmac_stream_clear(struct TC_AES_CMAC_ctx* ctx);
/* Finish a tag and reset the message state under the current key. */
TC_status tc_aes_cmac_final_keep(struct TC_AES_CMAC_ctx* ctx, uint8_t* tag);
#endif

/* Compile each cipher direction if a selected operation or a private
 * provider uses it. */
#define TC_AES_NEED_FORWARD                                                                        \
  (TC_AES_ENABLE_CBC_ENCRYPT || TC_AES_ENABLE_ECB_ENCRYPT || TC_AES_ENABLE_CTR ||                  \
   TC_AES_ENABLE_OFB || TC_AES_ENABLE_GCM || TC_AES_ENABLE_CCM || TC_AES_ENABLE_EAX ||             \
   TC_AES_ENABLE_EAX_PRIME || TC_AES_ENABLE_SIV || TC_AES_ENABLE_CMAC || TC_AES_KW_WRAP_MASK ||    \
   TC_AES_KWP_WRAP_MASK || TC_AES_CAVP || TC_PIV_SM_CORE || TC_AES_DYNAMIC_BLOCK_ENCRYPT_MASK ||   \
   TC_AES_DYNAMIC_CBC_ENCRYPT_MASK || TC_AES_DYNAMIC_CMAC_MASK ||                                  \
   TC_AES_DYNAMIC_CMAC_VERIFY_MASK || TC_AES_CBC_ENCRYPT_MASK || TC_AES_CTR_MASK ||                \
   TC_AES_OFB_MASK || TC_AES_BLOCK_ENCRYPT_MASK || TC_AN10922_HAVE_AES || TC_DRBG_HAVE_CTR ||      \
   TC_TWIC_OBJECT_ENCRYPT || TC_ENABLE_OSDP_SC)
#define TC_AES_NEED_INVERSE                                                                        \
  (TC_AES_ENABLE_CBC_DECRYPT || TC_AES_ENABLE_ECB_DECRYPT || TC_AES_KW_UNWRAP_MASK ||              \
   TC_AES_KWP_UNWRAP_MASK || TC_AES_CAVP || TC_PIV_SM_CORE || TC_AES_DYNAMIC_BLOCK_DECRYPT_MASK || \
   TC_AES_DYNAMIC_CBC_DECRYPT_MASK || TC_AES_CBC_DECRYPT_MASK || TC_AES_BLOCK_DECRYPT_MASK ||      \
   TC_TWIC_OBJECT_DECRYPT || TC_ENABLE_OSDP_SC)
/* AEAD modes that check one-shot input and output buffers. */
#define TC_AES_NEED_AEAD_BUFFERS                                                                   \
  (TC_AES_ENABLE_GCM || TC_AES_ENABLE_CCM || TC_AES_ENABLE_EAX || TC_AES_ENABLE_EAX_PRIME ||       \
   TC_AES_ENABLE_SIV)

typedef uint8_t state_t[4][4];
TC_status tc_aes_cipher(state_t* state, const uint8_t* round_key);
TC_status tc_aes_cipher_rounds(state_t* state, const uint8_t* round_key, uint8_t rounds);
#define TC_AES_NEED_VARIABLE_EXPANSION                                                             \
  ((TC_AES_GCM_WIDTH_MASK && !TC_AES_GCM_FIXED_KEY) || TC_AES_KW_WIDTH_MASK ||                     \
   TC_AES_CMAC_ONESHOT_MASK || (TC_AES_CMAC_STREAM_MASK && !TC_AES_CMAC_FIXED_STREAM) ||           \
   TC_AES_CCM_WIDTH_MASK || TC_AES_EAX_WIDTH_MASK || TC_AES_EAX_PRIME_WIDTH_MASK ||                \
   TC_AES_SIV_WIDTH_MASK || TC_AES_BINDING_KEY_MASK || TC_AN10922_HAVE_AES || TC_DRBG_HAVE_CTR ||  \
   TC_TWIC_OBJECT_ENCRYPT || TC_TWIC_OBJECT_DECRYPT || TC_ENABLE_OSDP_SC)
#if TC_AES_NEED_VARIABLE_EXPANSION
/* Expand a key whose length and storage the mode has already checked. */
TC_status tc_aes_expand_variable(uint8_t* schedule, TC_bytes key);
#endif
/* Inverse cipher rounds for the enabled decryption and unwrap operations. */
TC_status tc_aes_inverse_rounds(state_t* state, const uint8_t* round_key, uint8_t rounds);
#define TC_AES_FIXED_ROUNDS (TC_AES_KEY_BITS / 32 + 6)

#if TC_AES_NEED_FORWARD || TC_AES_NEED_INVERSE
/* An expanded key schedule and its round count, borrowed by a descriptor. */
typedef struct {
  const uint8_t* round_key;
  uint8_t rounds;
} tc_aes_block_key;
#endif

#if TC_AES_NEED_FORWARD
static inline TC_status tc_aes_block_encrypt(const void* key, uint8_t* block)
{
  const tc_aes_block_key* schedule = (const tc_aes_block_key*)key;
  return tc_aes_cipher_rounds((state_t*)block, schedule->round_key, schedule->rounds);
}

/* Forward-only descriptor for CTR, OFB, CBC encryption and the MACs. */
static inline tc_block_cipher tc_aes_block_cipher(const tc_aes_block_key* key)
{
  const tc_block_cipher cipher = {TC_AES_BLOCKLEN, key, tc_aes_block_encrypt, NULL};
  return cipher;
}
#endif

#if TC_AES_NEED_INVERSE
static inline TC_status tc_aes_block_decrypt(const void* key, uint8_t* block)
{
  const tc_aes_block_key* schedule = (const tc_aes_block_key*)key;
  return tc_aes_inverse_rounds((state_t*)block, schedule->round_key, schedule->rounds);
}

/* Descriptor with the inverse cipher, for CBC decryption. */
static inline tc_block_cipher tc_aes_block_cipher_inverse(const tc_aes_block_key* key)
{
  const tc_block_cipher cipher = {TC_AES_BLOCKLEN, key, NULL, tc_aes_block_decrypt};
  return cipher;
}
#endif

#if TC_AES_NEED_AEAD_BUFFERS
/*
 * One-shot AEAD text check. Both spans need storage unless empty, the output
 * holds input.length bytes, and input and output are exact aliases or fully
 * disjoint. Partial overlap is rejected.
 */
static inline int tc_aes_text_ok(TC_bytes input, TC_buffer output)
{
  if (!tc_internal_span_valid(input.data, input.length) || output.capacity < input.length)
    return 0;
  if (input.length == 0)
    return 1;
  return output.data != NULL &&
         ((const void*)input.data == (const void*)output.data ||
          tc_internal_ranges_disjoint(input.data, input.length, output.data, input.length));
}
#endif

#endif
