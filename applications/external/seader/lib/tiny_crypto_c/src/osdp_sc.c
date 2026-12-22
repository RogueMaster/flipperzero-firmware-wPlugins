/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include <tiny_crypto/osdp_sc.h>
#if TC_ENABLE_OSDP_SC
#include "aes_internal.h"
#include "iso9797_internal.h"
#include "internal.h"
#include <string.h>

enum { BLOCK = 16, SCHEDULE = 176, ROUNDS = 10, TAG = 4 };

/* The private session layout is byte-aligned. The chain holds the ACU's
 * random value during CHLNG and the expected cryptogram during authentication
 * before it is replaced by RMAC_I and then the last command or reply MAC. */
enum {
  PHASE,
  KEY_SELECTOR,
  CHAIN,
  ENC = CHAIN + BLOCK,
  MAC1 = ENC + SCHEDULE,
  MAC2 = MAC1 + SCHEDULE,
  STORAGE_SIZE = MAC2 + SCHEDULE
};
typedef char storage_size_matches[sizeof(TC_OSDP_SC_session) == STORAGE_SIZE ? 1 : -1];
enum {
  EMPTY,
  ACU_WAIT_CCRYPT,
  PD_WAIT_SCRYPT,
  ACU_WAIT_RMAC,
  ACU_SEND,
  ACU_RECEIVE,
  PD_RECEIVE,
  PD_SEND
};

static const uint8_t installation_key[BLOCK] = {0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37,
                                                0x38, 0x39, 0x3a, 0x3b, 0x3c, 0x3d, 0x3e, 0x3f};

static TC_bytes bytes(const void* data, size_t length)
{
  return (TC_bytes){(const uint8_t*)data, length};
}

void TC_OSDP_SC_clear(TC_OSDP_SC_session* session)
{
  TC_secure_zero(session, sizeof *session);
}

int TC_OSDP_SC_uses_installation_key(const TC_OSDP_SC_session* session)
{
  if (!session)
    return 0;
  const uint8_t phase = session->storage[PHASE];
  return phase >= ACU_SEND && phase <= PD_SEND && session->storage[KEY_SELECTOR] == 0;
}

static TC_OSDP_SC_result authentication_failure(TC_OSDP_SC_session* session)
{
  TC_OSDP_SC_clear(session);
  return TC_OSDP_SC_AUTH;
}

static int key_valid(const TC_OSDP_SC_key* configuration)
{
  if (!configuration)
    return 0;
  if (configuration->source == TC_OSDP_SC_INSTALLATION)
    return !configuration->scbk.length;
  const TC_bytes key = configuration->scbk;
  if (configuration->source != TC_OSDP_SC_PROVISIONED || key.length != BLOCK || !key.data)
    return 0;
  static const uint8_t zero_key[BLOCK] = {0};
  const int is_default = TC_ct_equal(key, bytes(installation_key, BLOCK)) == TC_OK;
  const int is_zero = TC_ct_equal(key, bytes(zero_key, BLOCK)) == TC_OK;
  return !(is_default | is_zero);
}

static void encrypt_block(const uint8_t* key, uint8_t block[BLOCK])
{
  /* The runtime S-box, if configured, was checked during key expansion. */
  (void)tc_aes_cipher_rounds((state_t*)block, key, ROUNDS);
}

static int initialize_keys(TC_OSDP_SC_session* session, const TC_OSDP_SC_key* configuration,
                           const uint8_t* random)
{
  static const uint8_t purpose[] = {0x82, 0x01, 0x02};
  const int provisioned = configuration->source == TC_OSDP_SC_PROVISIONED;
  const TC_bytes base = provisioned ? configuration->scbk : bytes(installation_key, BLOCK);
  uint8_t schedule[SCHEDULE];
  if (tc_aes_expand_variable(schedule, base) != TC_OK)
    return 0;
  for (size_t i = 0; i < sizeof purpose; ++i) {
    uint8_t key[BLOCK] = {0x01, purpose[i]};
    memcpy(key + 2, random, 6);
    encrypt_block(schedule, key);
    (void)tc_aes_expand_variable(session->storage + ENC + i * SCHEDULE, bytes(key, sizeof key));
    TC_secure_zero(key, sizeof key);
  }
  TC_secure_zero(schedule, sizeof schedule);
  session->storage[KEY_SELECTOR] = (uint8_t)provisioned;
  return 1;
}

static void cryptogram(const TC_OSDP_SC_session* session, const uint8_t* first,
                       const uint8_t* second, uint8_t result[BLOCK])
{
  memcpy(result, first, 8);
  memcpy(result + 8, second, 8);
  encrypt_block(session->storage + ENC, result);
}

static void initial_mac(const TC_OSDP_SC_session* session, uint8_t block[BLOCK])
{
  encrypt_block(session->storage + MAC1, block);
  encrypt_block(session->storage + MAC2, block);
}

static int crypto_buffers(TC_OSDP_SC_session* session, TC_buffer output, const TC_bytes* input,
                          size_t count)
{
  const TC_bytes writes[] = {bytes(session, sizeof *session), bytes(output.data, output.capacity)};
  return tc_internal_writes_disjoint(writes, sizeof writes / sizeof writes[0], input, count);
}

TC_OSDP_SC_result TC_OSDP_SC_acu_start(TC_OSDP_SC_session* session, const TC_OSDP_SC_key* key,
                                       TC_bytes acu_random)
{
  if (!key_valid(key) || acu_random.length != 8)
    return TC_OSDP_SC_ARGUMENT;
  const TC_bytes input[] = {bytes(key, sizeof *key), key->scbk, acu_random};
  if (!crypto_buffers(session, (TC_buffer){NULL, 0}, input, sizeof input / sizeof input[0]))
    return TC_OSDP_SC_ARGUMENT;
  if (session->storage[PHASE] != EMPTY || !initialize_keys(session, key, acu_random.data))
    return TC_OSDP_SC_STATE;
  memcpy(session->storage + CHAIN, acu_random.data, acu_random.length);
  session->storage[PHASE] = ACU_WAIT_CCRYPT;
  return TC_OSDP_SC_OK;
}

TC_OSDP_SC_result TC_OSDP_SC_pd_start(TC_OSDP_SC_session* session, const TC_OSDP_SC_key* key,
                                      TC_bytes acu_random, TC_bytes pd_random, TC_buffer pd_proof)
{
  if (!key_valid(key) || acu_random.length != 8 || pd_random.length != 8)
    return TC_OSDP_SC_ARGUMENT;
  const TC_bytes input[] = {bytes(key, sizeof *key), key->scbk, acu_random, pd_random};
  if (!crypto_buffers(session, pd_proof, input, sizeof input / sizeof input[0]))
    return TC_OSDP_SC_ARGUMENT;
  if (session->storage[PHASE] != EMPTY)
    return TC_OSDP_SC_STATE;
  if (pd_proof.capacity < BLOCK)
    return TC_OSDP_SC_LIMIT;
  if (!initialize_keys(session, key, acu_random.data))
    return TC_OSDP_SC_STATE;
  cryptogram(session, acu_random.data, pd_random.data, pd_proof.data);
  cryptogram(session, pd_random.data, acu_random.data, session->storage + CHAIN);
  session->storage[PHASE] = PD_WAIT_SCRYPT;
  return TC_OSDP_SC_OK;
}

TC_OSDP_SC_result TC_OSDP_SC_acu_verify(TC_OSDP_SC_session* session, TC_bytes pd_random,
                                        TC_bytes pd_proof, TC_buffer acu_proof)
{
  const TC_bytes input[] = {pd_random, pd_proof};
  if (pd_random.length != 8 || pd_proof.length != BLOCK ||
      !crypto_buffers(session, acu_proof, input, sizeof input / sizeof input[0]))
    return TC_OSDP_SC_ARGUMENT;
  if (session->storage[PHASE] != ACU_WAIT_CCRYPT)
    return TC_OSDP_SC_STATE;
  if (acu_proof.capacity < BLOCK)
    return TC_OSDP_SC_LIMIT;
  uint8_t block[BLOCK];
  cryptogram(session, session->storage + CHAIN, pd_random.data, block);
  if (TC_ct_equal(bytes(block, BLOCK), pd_proof) != TC_OK) {
    TC_secure_zero(block, sizeof block);
    return authentication_failure(session);
  }
  cryptogram(session, pd_random.data, session->storage + CHAIN, block);
  memcpy(acu_proof.data, block, BLOCK);
  initial_mac(session, block);
  memcpy(session->storage + CHAIN, block, BLOCK);
  TC_secure_zero(block, sizeof block);
  session->storage[PHASE] = ACU_WAIT_RMAC;
  return TC_OSDP_SC_OK;
}

TC_OSDP_SC_result TC_OSDP_SC_pd_complete(TC_OSDP_SC_session* session, TC_bytes acu_proof,
                                         TC_buffer initial_rmac)
{
  if (acu_proof.length != BLOCK || !crypto_buffers(session, initial_rmac, &acu_proof, 1))
    return TC_OSDP_SC_ARGUMENT;
  if (session->storage[PHASE] != PD_WAIT_SCRYPT)
    return TC_OSDP_SC_STATE;
  if (initial_rmac.capacity < BLOCK)
    return TC_OSDP_SC_LIMIT;
  uint8_t* chain = session->storage + CHAIN;
  if (TC_ct_equal(bytes(chain, BLOCK), acu_proof) != TC_OK)
    return authentication_failure(session);
  initial_mac(session, chain);
  memcpy(initial_rmac.data, chain, BLOCK);
  session->storage[PHASE] = PD_RECEIVE;
  return TC_OSDP_SC_OK;
}

TC_OSDP_SC_result TC_OSDP_SC_acu_complete(TC_OSDP_SC_session* session, TC_bytes initial_rmac)
{
  if (initial_rmac.length != BLOCK ||
      !crypto_buffers(session, (TC_buffer){NULL, 0}, &initial_rmac, 1))
    return TC_OSDP_SC_ARGUMENT;
  if (session->storage[PHASE] != ACU_WAIT_RMAC)
    return TC_OSDP_SC_STATE;
  if (TC_ct_equal(bytes(session->storage + CHAIN, BLOCK), initial_rmac) != TC_OK)
    return authentication_failure(session);
  session->storage[PHASE] = ACU_SEND;
  return TC_OSDP_SC_OK;
}

/* CBC with the prior MAC as ICV. Only the final block uses S-MAC2.
 * A complete final block is already aligned and takes no MAC padding. */
static void message_mac(const TC_OSDP_SC_session* session, TC_bytes prefix, TC_bytes ciphertext,
                        uint8_t mac[BLOCK])
{
  const TC_bytes parts[] = {prefix, ciphertext};
  size_t used = 0;
  memcpy(mac, session->storage + CHAIN, BLOCK);
  for (size_t i = 0; i < sizeof parts / sizeof parts[0]; ++i) {
    TC_bytes part = parts[i];
    while (part.length != 0) {
      if (used == BLOCK) {
        encrypt_block(session->storage + MAC1, mac);
        used = 0;
      }
      const size_t available = BLOCK - used;
      const size_t length = part.length < available ? part.length : available;
      tc_internal_xor(mac + used, part.data, length);
      used += length;
      part.data += length;
      part.length -= length;
    }
  }
  if (used < BLOCK)
    mac[used] ^= 0x80;
  encrypt_block(session->storage + MAC2, mac);
}

static TC_status data_cipher(const TC_OSDP_SC_session* session, uint8_t* data, size_t length,
                             int encrypt)
{
  const tc_aes_block_key key = {session->storage + ENC, ROUNDS};
  uint8_t iv[BLOCK];
  for (size_t i = 0; i < BLOCK; ++i)
    iv[i] = (uint8_t)~session->storage[CHAIN + i];
  TC_status result;
  if (encrypt) {
    const tc_block_cipher cipher = tc_aes_block_cipher(&key);
    result = tc_block_cbc_encrypt(&cipher, iv, data, length);
  } else {
    const tc_block_cipher cipher = tc_aes_block_cipher_inverse(&key);
    result = tc_block_cbc_decrypt(&cipher, iv, data, length);
  }
  TC_secure_zero(iv, sizeof iv);
  return result;
}

static size_t remove_padding(uint8_t* data, size_t length)
{
  /* Only the last block can contain padding, and the encrypted form carries
   * at least one byte of data. The caller has already verified the MAC. */
  const size_t padding = tc_internal_iso9797_pad80_length(data + length - BLOCK, BLOCK);
  if (padding == 0 || padding == length)
    return 0;
  const size_t plaintext_length = length - padding;
  TC_secure_zero(data + plaintext_length, padding);
  return plaintext_length;
}

TC_OSDP_SC_result TC_OSDP_SC_ciphertext_size(size_t plaintext, size_t* ciphertext)
{
  const size_t blocks = plaintext ? plaintext / BLOCK + 1u : 0;
  if (!ciphertext || blocks > SIZE_MAX / BLOCK)
    return TC_OSDP_SC_ARGUMENT;
  *ciphertext = blocks * BLOCK;
  return TC_OSDP_SC_OK;
}

TC_OSDP_SC_result TC_OSDP_SC_seal(TC_OSDP_SC_session* session, TC_bytes prefix, TC_bytes plaintext,
                                  TC_buffer ciphertext, TC_buffer tag)
{
  const TC_bytes reads[] = {prefix, plaintext};
  const TC_bytes writes[] = {bytes(session, sizeof *session),
                             bytes(ciphertext.data, ciphertext.capacity),
                             bytes(tag.data, tag.capacity)};
  size_t length;
  if (!tc_internal_writes_disjoint(writes, sizeof writes / sizeof writes[0], reads,
                                   sizeof reads / sizeof reads[0]) ||
      TC_OSDP_SC_ciphertext_size(plaintext.length, &length) != TC_OSDP_SC_OK)
    return TC_OSDP_SC_ARGUMENT;
  const int reply = session->storage[PHASE] == PD_SEND;
  if (!reply && session->storage[PHASE] != ACU_SEND)
    return TC_OSDP_SC_STATE;
  if (ciphertext.capacity < length || tag.capacity < TAG)
    return TC_OSDP_SC_LIMIT;
  if (length != 0) {
    memcpy(ciphertext.data, plaintext.data, plaintext.length);
    tc_internal_iso9797_pad80_write(ciphertext.data + plaintext.length, length - plaintext.length);
    if (data_cipher(session, ciphertext.data, length, 1) != TC_OK) {
      TC_secure_zero(ciphertext.data, length);
      return authentication_failure(session);
    }
  }
  uint8_t mac[BLOCK];
  message_mac(session, prefix, bytes(ciphertext.data, length), mac);
  memcpy(tag.data, mac, TAG);
  memcpy(session->storage + CHAIN, mac, BLOCK);
  TC_secure_zero(mac, sizeof mac);
  session->storage[PHASE] = reply ? PD_RECEIVE : ACU_RECEIVE;
  return TC_OSDP_SC_OK;
}

TC_OSDP_SC_result TC_OSDP_SC_open(TC_OSDP_SC_session* session, TC_bytes prefix, TC_bytes ciphertext,
                                  TC_bytes tag, TC_buffer plaintext, size_t* written)
{
  const TC_bytes reads[] = {prefix, ciphertext, tag};
  const TC_bytes writes[] = {bytes(session, sizeof *session),
                             bytes(plaintext.data, plaintext.capacity),
                             bytes(written, sizeof *written)};
  if (tag.length != TAG || ciphertext.length % BLOCK != 0 ||
      !tc_internal_writes_disjoint(writes, sizeof writes / sizeof writes[0], reads,
                                   sizeof reads / sizeof reads[0]))
    return TC_OSDP_SC_ARGUMENT;
  const int reply = session->storage[PHASE] == ACU_RECEIVE;
  if (!reply && session->storage[PHASE] != PD_RECEIVE)
    return TC_OSDP_SC_STATE;
  if (plaintext.capacity < ciphertext.length)
    return TC_OSDP_SC_LIMIT;

  uint8_t mac[BLOCK];
  message_mac(session, prefix, ciphertext, mac);
  if (TC_ct_equal(bytes(mac, TAG), tag) != TC_OK) {
    TC_secure_zero(mac, sizeof mac);
    return authentication_failure(session);
  }
  size_t length = 0;
  if (ciphertext.length != 0) {
    memcpy(plaintext.data, ciphertext.data, ciphertext.length);
    if (data_cipher(session, plaintext.data, ciphertext.length, 0) == TC_OK)
      length = remove_padding(plaintext.data, ciphertext.length);
    if (!length) {
      TC_secure_zero(mac, sizeof mac);
      TC_secure_zero(plaintext.data, ciphertext.length);
      return authentication_failure(session);
    }
  }
  memcpy(session->storage + CHAIN, mac, BLOCK);
  TC_secure_zero(mac, sizeof mac);
  session->storage[PHASE] = reply ? ACU_SEND : PD_SEND;
  *written = length;
  return TC_OSDP_SC_OK;
}

#endif
