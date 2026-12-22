/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * DES block cipher and key schedule shared by the modes (des_modes.c) and
 * MACs (des_mac.c). */
#ifndef TC_DES_INTERNAL_H_
#define TC_DES_INTERNAL_H_

#include <tiny_crypto/des.h>
#include "block_cipher_internal.h"

/* 8 bytes selects single DES. 16 and 24 bytes select TDEA when it is built. */
static inline int tc_des_ctx_keylen_supported(size_t keylen)
{
#if TC_DES_ENABLE_TDES
  if (keylen == TC_DES_KEYLEN_2KEY || keylen == TC_DES_KEYLEN_3KEY)
    return 1;
#endif
  return keylen == TC_DES_KEYLEN;
}

/* CMAC and ISO 9797-1 select TDEA independently of the cipher mode gate. */
#define TC_DES_TDEA_PRIMITIVE                                                                      \
  (TC_SCP_TDEA_CORE || (TC_DES_PUBLIC && TC_DES_ENABLE_TDES) || TC_DES_ISO9797_CBC_MASK ||         \
   TC_AN10922_HAVE_TDEA ||                                                                         \
   ((TC_DES_CMAC_STREAM_MASK | TC_DES_CMAC_GENERATE_ONESHOT_MASK | TC_DES_CMAC_VERIFY_MASK |       \
     TC_DES_BINDING_KEY_MASK) &                                                                    \
    6))

/* A width bit identifies the key bundle independently of its schedule size. */
static inline unsigned tc_des_key_width(size_t key_bytes)
{
  return key_bytes == TC_DES_KEYLEN        ? 1u
         : key_bytes == TC_DES_KEYLEN_2KEY ? 2u
         : key_bytes == TC_DES_KEYLEN_3KEY ? 4u
                                           : 0u;
}

#define TC_DES_NEED_FORWARD                                                                        \
  (TC_SCP_TDEA_CORE || TC_DES_ENABLE_ECB_ENCRYPT || TC_DES_ENABLE_CBC_ENCRYPT ||                   \
   TC_DES_ENABLE_CBC_DECRYPT_INVERSE || TC_DES_ENABLE_CTR || TC_DES_ENABLE_OFB ||                  \
   TC_DES_PUBLIC_CFB(1) || TC_DES_PUBLIC_CFB(8) || TC_DES_PUBLIC_CFB(64) ||                        \
   TC_DES_CMAC_STREAM_MASK || TC_DES_CMAC_GENERATE_ONESHOT_MASK || TC_DES_CMAC_VERIFY_MASK ||      \
   TC_DES_ISO9797_MASK || TC_AN10922_HAVE_TDEA || TC_DES_BINDING_MASK(BLOCK_ENCRYPT) ||            \
   TC_DES_BINDING_MASK(CBC_ENCRYPT) || TC_DES_BINDING_MASK(CBC_DECRYPT_INVERSE) ||                 \
   TC_DES_BINDING_STREAM_MASK)
#define TC_DES_NEED_INVERSE                                                                        \
  (TC_SCP01_ENABLE_CARD || TC_SCP02_ENABLE_CARD || TC_DES_ENABLE_ECB_DECRYPT ||                    \
   TC_DES_ENABLE_CBC_DECRYPT || TC_DES_ENABLE_CBC_ENCRYPT_INVERSE ||                               \
   TC_DES_BINDING_MASK(BLOCK_DECRYPT) || TC_DES_BINDING_MASK(CBC_DECRYPT) ||                       \
   TC_DES_BINDING_MASK(CBC_ENCRYPT_INVERSE))

/* Reject weak and semi-weak component keys and bundles that collapse to
 * single DES. keylen is 8, 16 or 24. */
int tc_des_bundle_is_rejected(const uint8_t* key, size_t keylen);
/* Compare effective DES keys while ignoring parity bits. */
int tc_des_keys_equal(const uint8_t* left, const uint8_t* right);
/* Expand one 8-byte key into 16 round subkeys. */
void tc_des_key_schedule(TC_DES_round_key* sk, const uint8_t* key);
/* Expand an 8-byte key into 16 subkeys, or a 16- or 24-byte TDEA bundle into
 * 48 subkeys (K1, K2, K3). keylen is 8, 16 or 24 and sk holds enough rows. */
void tc_des_schedule_key(TC_DES_round_key* sk, const uint8_t* key, size_t keylen);
/* Encrypt or decrypt one block with a 16-subkey schedule. */
void tc_des_cipher_block(const TC_DES_round_key* sk, uint8_t* buf, int decrypt);
/* ISO 9797-1 output transformation 3: decrypt with K2, encrypt with the
 * selected final schedule (K1 for two keys, K3 for three). */
static inline void tc_des_retail_mac_finish(const TC_DES_round_key* schedule,
                                            const TC_DES_round_key* final, uint8_t tag[8])
{
  tc_des_cipher_block(schedule + 16, tag, 1);
  tc_des_cipher_block(final, tag, 0);
}

/* One DES stage, or the TDEA encrypt-decrypt-encrypt bundle when triple. */
void tc_des_encrypt_scheduled(const void* schedule, uint8_t block[TC_DES_BLOCKLEN], int triple);
/* Inverse of tc_des_encrypt_scheduled: D(K3), E(K2), D(K1) when triple. */
void tc_des_decrypt_scheduled(const void* schedule, uint8_t block[TC_DES_BLOCKLEN], int triple);

#if TC_DES_CMAC_KDF
TC_status tc_des_cmac_kdf_init(struct TC_DES_CMAC_ctx* ctx, TC_bytes key, unsigned widths);
TC_status tc_des_cmac_kdf_update(struct TC_DES_CMAC_ctx* ctx, TC_bytes data);
void tc_des_cmac_kdf_clear(struct TC_DES_CMAC_ctx* ctx);
/* Write the full tag of a live streaming CMAC context and reset it to the
 * start of a new message under the same key, for the KBKDF, which derives
 * many blocks under one key. A cipher failure wipes the context. */
TC_status tc_des_cmac_final_keep(struct TC_DES_CMAC_ctx* ctx, uint8_t* tag);
#endif

/* A DES schedule, or a TDEA bundle when triple, borrowed by a descriptor. */
typedef struct {
  const void* schedule;
  int triple;
} tc_des_block_key;

#define TC_DES_NEED_CFB(bits) ((TC_DES_PUBLIC_CFB(bits)) || TC_DES_BINDING_CFB_MASK(bits))
#define TC_DES_CFB_ENCRYPTS(bits)                                                                  \
  ((TC_DES_ENABLE_CFB##bits##_ENCRYPT) || TC_DES_BINDING_MASK(CFB##bits##_ENCRYPT))
#define TC_DES_CFB_DECRYPTS(bits)                                                                  \
  ((TC_DES_ENABLE_CFB##bits##_DECRYPT) || TC_DES_BINDING_MASK(CFB##bits##_DECRYPT))

/* The caller validates spans and the feedback state before borrowing them. */
#if TC_DES_NEED_CFB(1)
static inline size_t tc_des_cfb1_bytes(size_t bits)
{
  return bits / 8u + (bits % 8u != 0);
}
TC_status tc_des_cfb1_apply(const tc_des_block_key* key, uint8_t* iv, uint8_t* buf,
                            size_t bit_length, int decrypt);
#endif
#if TC_DES_NEED_CFB(8)
TC_status tc_des_cfb8_apply(const tc_des_block_key* key, uint8_t* iv, uint8_t* buf, size_t length,
                            int decrypt);
#endif
#if TC_DES_NEED_CFB(64)
TC_status tc_des_cfb64_apply(const tc_des_block_key* key, uint8_t* iv, uint8_t* finished,
                             uint8_t* buf, size_t length, int decrypt);
#endif

/* The DES block cipher cannot fail. */
static inline TC_status tc_des_block_encrypt(const void* key, uint8_t* block)
{
  const tc_des_block_key* bundle = (const tc_des_block_key*)key;
  tc_des_encrypt_scheduled(bundle->schedule, block, bundle->triple);
  return TC_OK;
}

static inline TC_status tc_des_block_decrypt(const void* key, uint8_t* block)
{
  const tc_des_block_key* bundle = (const tc_des_block_key*)key;
  tc_des_decrypt_scheduled(bundle->schedule, block, bundle->triple);
  return TC_OK;
}

#if defined(TC_TEST_DES_FAULT)
/* Test seam: the test supplies a forward and an inverse cipher that fail on
 * request, so the failure paths shared with fallible AES backends can run
 * with DES. */
TC_status tc_test_des_block_encrypt(const void* key, uint8_t* block);
TC_status tc_test_des_block_decrypt(const void* key, uint8_t* block);
#define TC_DES_DESCRIPTOR_ENCRYPT tc_test_des_block_encrypt
#define TC_DES_DESCRIPTOR_DECRYPT tc_test_des_block_decrypt
#else
#define TC_DES_DESCRIPTOR_ENCRYPT tc_des_block_encrypt
#define TC_DES_DESCRIPTOR_DECRYPT tc_des_block_decrypt
#endif

/* Forward-only descriptor for the stream modes, CBC encryption and the MACs. */
static inline tc_block_cipher tc_des_block_cipher(const tc_des_block_key* key)
{
  const tc_block_cipher cipher = {TC_DES_BLOCKLEN, key, TC_DES_DESCRIPTOR_ENCRYPT, NULL};
  return cipher;
}

/* Descriptor with the inverse cipher, for CBC decryption. */
static inline tc_block_cipher tc_des_block_cipher_inverse(const tc_des_block_key* key)
{
  const tc_block_cipher cipher = {TC_DES_BLOCKLEN, key, NULL, TC_DES_DESCRIPTOR_DECRYPT};
  return cipher;
}

/* Descriptor with the two directions swapped, so CBC encryption runs the
 * inverse cipher and CBC decryption the forward one. */
static inline tc_block_cipher tc_des_block_cipher_swapped(const tc_des_block_key* key)
{
  const tc_block_cipher cipher = {
      TC_DES_BLOCKLEN,
      key,
#if TC_DES_NEED_INVERSE
      TC_DES_DESCRIPTOR_DECRYPT,
#else
      NULL,
#endif
#if TC_DES_NEED_FORWARD
      TC_DES_DESCRIPTOR_ENCRYPT,
#else
      NULL,
#endif
  };
  return cipher;
}

#endif
