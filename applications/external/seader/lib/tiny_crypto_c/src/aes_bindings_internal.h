/* SPDX-License-Identifier: GPL-2.0-or-later
 * Native AES interfaces used by the Rust static bindings. The caller owns
 * the key schedule and any stream state. */
#ifndef TC_AES_BINDINGS_INTERNAL_H_
#define TC_AES_BINDINGS_INTERNAL_H_
#include <tiny_crypto/aes.h>

#if TC_ENABLE_AES && TC_AES_BINDING_KEY_MASK

/* Expand a key into exactly 176, 208 or 240 schedule bytes. */
TC_status tc_aes_binding_key_init(TC_buffer schedule, TC_bytes key);

#if TC_AES_BLOCK_ENCRYPT_MASK
TC_status tc_aes_binding_encrypt_block(TC_bytes schedule, TC_buffer block);
#endif
#if TC_AES_BLOCK_DECRYPT_MASK
TC_status tc_aes_binding_decrypt_block(TC_bytes schedule, TC_buffer block);
#endif

#if TC_AES_CBC_ENCRYPT_MASK || TC_AES_CBC_DECRYPT_MASK
typedef struct {
  uint8_t iv[TC_AES_BLOCKLEN];
  uint8_t active;
} tc_aes_cbc_stream;
#endif
#if TC_AES_CBC_ENCRYPT_MASK
TC_status tc_aes_iv_cbc_encrypt(TC_bytes schedule, tc_aes_cbc_stream* stream, TC_buffer blocks);
#endif
#if TC_AES_CBC_DECRYPT_MASK
TC_status tc_aes_iv_cbc_decrypt(TC_bytes schedule, tc_aes_cbc_stream* stream, TC_buffer blocks);
#endif
#if TC_AES_CTR_MASK
typedef struct {
  uint8_t counter[TC_AES_BLOCKLEN];
  uint8_t keystream[TC_AES_BLOCKLEN];
  uint8_t used;
  uint8_t exhausted;
} tc_aes_ctr_stream;

TC_status tc_aes_iv_ctr_apply(TC_bytes schedule, tc_aes_ctr_stream* stream, TC_buffer payload);
#endif
#if TC_AES_OFB_MASK
typedef struct {
  uint8_t feedback[TC_AES_BLOCKLEN];
  uint8_t used;
} tc_aes_ofb_stream;

TC_status tc_aes_iv_ofb_apply(TC_bytes schedule, tc_aes_ofb_stream* stream, TC_buffer payload);
#endif

#endif
#endif
