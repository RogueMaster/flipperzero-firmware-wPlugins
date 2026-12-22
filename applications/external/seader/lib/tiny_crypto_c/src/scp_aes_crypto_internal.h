/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */

#ifndef TC_SCP_AES_CRYPTO_INTERNAL_H
#define TC_SCP_AES_CRYPTO_INTERNAL_H

/* Private to scp_aes_message.c. */
static int messaging_key_valid(TC_bytes key)
{
  return tc_internal_span_valid(key.data, key.length) &&
         TC_AES_WIDTH_ALLOWED(TC_AES_MESSAGING_WIDTHS, key.length);
}

static int messaging_mode_valid(TC_SCP03_mode mode)
{
  return mode == TC_SCP03_S8 || mode == TC_SCP03_S16;
}

static TC_SCP_result scp_aes_cmac_parts(TC_bytes key, const TC_bytes* parts, size_t part_count,
                                        uint8_t tag[16])
{
  TC_AES_dynamic_CMAC cmac;
  size_t index;
  if (TC_AES_dynamic_CMAC_init(&cmac, key) != TC_OK)
    return TC_SCP_ERROR;
  for (index = 0; index < part_count; ++index) {
    if (TC_AES_dynamic_CMAC_update(&cmac, parts[index]) != TC_OK) {
      TC_AES_dynamic_CMAC_clear(&cmac);
      return TC_SCP_ERROR;
    }
  }
  if (TC_AES_dynamic_CMAC_final(&cmac, (TC_buffer){tag, 16}) != TC_OK) {
    TC_AES_dynamic_CMAC_clear(&cmac);
    return TC_SCP_ERROR;
  }
  return TC_SCP_OK;
}

static int scp_aes_status_protected(uint16_t status_word)
{
  return status_word == 0x9000u || (status_word & 0xff00u) == 0x6200u ||
         (status_word & 0xff00u) == 0x6300u;
}

static TC_SCP_result scp_aes_response_mac(TC_bytes session_rmac, TC_SCP03_mode mode,
                                          TC_bytes chaining_value, TC_bytes response_data,
                                          uint16_t status_word, TC_buffer mac)
{
  uint8_t status[2];
  uint8_t tag[16];
  TC_bytes parts[3];
  TC_SCP_result result;
  if (!messaging_key_valid(session_rmac) || !messaging_mode_valid(mode) ||
      chaining_value.length != 16 ||
      !tc_internal_span_valid(chaining_value.data, chaining_value.length) ||
      !tc_internal_span_valid(response_data.data, response_data.length))
    return TC_SCP_ARGUMENT;
  if (!scp_aes_status_protected(status_word))
    return TC_SCP_UNSUPPORTED;
  result = tc_scp_output_check(mac, (size_t)mode);
  if (result != TC_SCP_OK)
    return result;
  status[0] = (uint8_t)(status_word >> 8);
  status[1] = (uint8_t)status_word;
  parts[0] = chaining_value;
  parts[1] = response_data;
  parts[2] = (TC_bytes){status, sizeof status};
  result = scp_aes_cmac_parts(session_rmac, parts, 3, tag);
  if (result == TC_SCP_OK)
    memcpy(mac.data, tag, (size_t)mode);
  TC_secure_zero(tag, sizeof tag);
  return result;
}

static TC_SCP_result scp_aes_cipher_prepare(TC_bytes key, uint32_t counter, int response,
                                            TC_AES_dynamic_key* cipher, uint8_t iv[16])
{
  if (!messaging_key_valid(key) || counter == 0)
    return TC_SCP_ARGUMENT;
  memset(iv, 0, 16);
  iv[12] = (uint8_t)(counter >> 24);
  iv[13] = (uint8_t)(counter >> 16);
  iv[14] = (uint8_t)(counter >> 8);
  iv[15] = (uint8_t)counter;
  if (response)
    iv[0] = 0x80;
  if (TC_AES_dynamic_key_init(cipher, key) != TC_OK ||
      TC_AES_dynamic_encrypt(cipher, (TC_buffer){iv, 16}) != TC_OK) {
    TC_AES_dynamic_key_clear(cipher);
    TC_secure_zero(iv, 16);
    return TC_SCP_ERROR;
  }
  return TC_SCP_OK;
}

static TC_SCP_result scp_aes_ciphertext_length(size_t clear_length, size_t* length)
{
  const size_t padding = clear_length == 0 ? 0 : 16u - clear_length % 16u;
  if (clear_length > SIZE_MAX - padding)
    return TC_SCP_LIMIT;
  *length = clear_length + padding;
  return TC_SCP_OK;
}

static TC_SCP_result scp_aes_encrypt(TC_bytes key, uint32_t counter, int response,
                                     TC_bytes plaintext, TC_buffer ciphertext, size_t* written)
{
  TC_AES_dynamic_key cipher;
  uint8_t iv[16];
  size_t needed;
  TC_SCP_result result;
  if (written == NULL || !tc_internal_span_valid(plaintext.data, plaintext.length) ||
      !tc_internal_span_valid(ciphertext.data, ciphertext.capacity) ||
      !tc_internal_ranges_disjoint(ciphertext.data, ciphertext.capacity, plaintext.data,
                                   plaintext.length))
    return TC_SCP_ARGUMENT;
  if (plaintext.length == 0) {
    *written = 0;
    return TC_SCP_OK;
  }
  result = scp_aes_ciphertext_length(plaintext.length, &needed);
  if (result != TC_SCP_OK)
    return result;
  if (ciphertext.capacity < needed)
    return TC_SCP_LIMIT;
  result = scp_aes_cipher_prepare(key, counter, response, &cipher, iv);
  if (result != TC_SCP_OK)
    return result;
  memcpy(ciphertext.data, plaintext.data, plaintext.length);
  tc_internal_iso9797_pad80_write(ciphertext.data + plaintext.length, needed - plaintext.length);
  if (TC_AES_dynamic_CBC_encrypt(&cipher, (TC_buffer){iv, 16},
                                 (TC_buffer){ciphertext.data, needed}) != TC_OK) {
    TC_secure_zero(ciphertext.data, needed);
    result = TC_SCP_ERROR;
  } else {
    *written = needed;
  }
  TC_AES_dynamic_key_clear(&cipher);
  TC_secure_zero(iv, sizeof iv);
  return result;
}

static TC_SCP_result scp_aes_decrypt(TC_bytes key, uint32_t counter, int response,
                                     TC_buffer ciphertext, size_t* written)
{
  TC_AES_dynamic_key cipher;
  uint8_t iv[16];
  size_t padding;
  TC_SCP_result result;
  if (written == NULL || !tc_internal_span_valid(ciphertext.data, ciphertext.capacity) ||
      (ciphertext.capacity != 0 && ciphertext.capacity % 16u != 0))
    return TC_SCP_ARGUMENT;
  if (ciphertext.capacity == 0) {
    *written = 0;
    return TC_SCP_OK;
  }
  result = scp_aes_cipher_prepare(key, counter, response, &cipher, iv);
  if (result != TC_SCP_OK)
    return result;
  if (TC_AES_dynamic_CBC_decrypt(&cipher, (TC_buffer){iv, 16}, ciphertext) != TC_OK) {
    result = TC_SCP_ERROR;
  } else {
    padding = tc_internal_iso9797_pad80_length(ciphertext.data + ciphertext.capacity - 16u, 16u);
    if (padding == 0) {
      TC_secure_zero(ciphertext.data, ciphertext.capacity);
      result = TC_SCP_INVALID;
    } else {
      *written = ciphertext.capacity - padding;
      TC_secure_zero(ciphertext.data + *written, padding);
    }
  }
  TC_AES_dynamic_key_clear(&cipher);
  TC_secure_zero(iv, sizeof iv);
  return result;
}

#endif
