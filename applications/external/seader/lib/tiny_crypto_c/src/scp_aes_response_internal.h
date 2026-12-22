/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */

#ifndef TC_SCP_AES_RESPONSE_INTERNAL_H
#define TC_SCP_AES_RESPONSE_INTERNAL_H

/* Private to scp_aes_message.c. */
#if TC_AES_MESSAGING_HOST
static TC_SCP_result scp_aes_session_response_ne(uint32_t protocol, TC_buffer storage,
                                                 uint32_t clear_ne, uint32_t* protected_ne)
{
  const tc_scp_aes_session* session = tc_scp_aes_session_get(storage, protocol);
  if (session == NULL || clear_ne > TC_APDU_SHORT_MAX_NE || protected_ne == NULL ||
      !tc_internal_ranges_disjoint(storage.data, storage.capacity, protected_ne,
                                   sizeof *protected_ne))
    return TC_SCP_ARGUMENT;
  if (!tc_scp_aes_session_active(session, TC_SCP_ROLE_HOST) || !scp_aes_expects_response(session))
    return TC_SCP_INVALID;

  size_t data_length = clear_ne;
  if (session->security_level & TC_SCP_SECURITY_R_ENCRYPTION) {
    const TC_SCP_result result = scp_aes_ciphertext_length(clear_ne, &data_length);
    if (result != TC_SCP_OK)
      return result;
  }
  if (session->security_level & TC_SCP_SECURITY_R_MAC)
    data_length += session->mode;
  *protected_ne =
      (uint32_t)(data_length <= TC_APDU_SHORT_MAX_NE ? data_length : TC_APDU_SHORT_MAX_NE);
  return TC_SCP_OK;
}

static TC_SCP_result scp_aes_session_response_unprotect(uint32_t protocol, TC_buffer storage,
                                                        TC_bytes protected_response_data,
                                                        uint16_t status_word, TC_buffer clear_data,
                                                        size_t* written)
{
  tc_scp_aes_session* session = tc_scp_aes_session_get(storage, protocol);
  TC_SCP03_session_keys keys;
  TC_SCP_result result;
  size_t protected_length = protected_response_data.length;
  size_t clear_length;
  uint8_t expected[16];
  if (session == NULL || written == NULL)
    return TC_SCP_ARGUMENT;
  if (!tc_scp_aes_session_active(session, TC_SCP_ROLE_HOST) || !session->pending_response)
    return TC_SCP_INVALID;
  if (!scp_aes_session_io_valid(session, protected_response_data, clear_data, (TC_bytes){NULL, 0},
                                (TC_bytes){(const uint8_t*)written, sizeof *written}))
    return TC_SCP_ARGUMENT;
  if (!scp_aes_status_protected(status_word)) {
    if (protected_length != 0)
      goto invalid_response;
    *written = 0;
    session->pending_response = 0;
    return TC_SCP_OK;
  }

  const size_t mac_length = message_mac_length(session, 1);
  if (protected_length < mac_length)
    goto invalid_response;
  protected_length -= mac_length;
  if (clear_data.capacity < protected_length)
    return TC_SCP_LIMIT;

  tc_scp_aes_session_keys(session, &keys);
  if (mac_length != 0) {
    result = scp_aes_response_mac(
        (TC_bytes){keys.response_mac.data, keys.key_length}, (TC_SCP03_mode)session->mode,
        (TC_bytes){session->chaining_value, sizeof session->chaining_value},
        (TC_bytes){protected_response_data.data, protected_length}, status_word,
        (TC_buffer){expected, mac_length});
    if (result != TC_SCP_OK ||
        TC_ct_equal((TC_bytes){expected, mac_length},
                    (TC_bytes){protected_response_data.data + protected_length, mac_length}) !=
            TC_OK)
      goto invalid_response;
  }
  if (protected_length != 0)
    memcpy(clear_data.data, protected_response_data.data, protected_length);
  clear_length = protected_length;
  if (session->security_level & TC_SCP_SECURITY_R_ENCRYPTION) {
    result =
        scp_aes_decrypt((TC_bytes){keys.encryption.data, keys.key_length}, session->command_counter,
                        1, (TC_buffer){clear_data.data, clear_length}, &clear_length);
    if (result != TC_SCP_OK)
      goto invalid_response;
  }
  *written = clear_length;
  session->pending_response = 0;
  TC_secure_zero(expected, sizeof expected);
  return TC_SCP_OK;

invalid_response:
  TC_secure_zero(expected, sizeof expected);
  TC_secure_zero(clear_data.data, clear_data.capacity);
  tc_scp_aes_session_abort(protocol, storage);
  return TC_SCP_INVALID;
}
#endif

#if TC_AES_MESSAGING_CARD
static TC_SCP_result scp_aes_session_response_protect(uint32_t protocol, TC_buffer storage,
                                                      TC_bytes response_data, uint16_t status_word,
                                                      TC_buffer output, size_t* written)
{
  tc_scp_aes_session* session = tc_scp_aes_session_get(storage, protocol);
  TC_SCP03_session_keys keys;
  TC_SCP_result result;
  size_t data_length = response_data.length;
  if (session == NULL || written == NULL)
    return TC_SCP_ARGUMENT;
  if (!tc_scp_aes_session_active(session, TC_SCP_ROLE_CARD) || !session->pending_response)
    return TC_SCP_INVALID;
  if (!scp_aes_session_io_valid(session, response_data, output, (TC_bytes){NULL, 0},
                                (TC_bytes){(const uint8_t*)written, sizeof *written}))
    return TC_SCP_ARGUMENT;
  if (!scp_aes_status_protected(status_word)) {
    if (response_data.length != 0)
      return TC_SCP_ARGUMENT;
    *written = 0;
    session->pending_response = 0;
    return TC_SCP_OK;
  }

  const int encrypt = (session->security_level & TC_SCP_SECURITY_R_ENCRYPTION) != 0;
  const size_t mac_length = message_mac_length(session, 1);
  size_t total;
  result = protected_capacity(data_length, (unsigned)encrypt, mac_length, &total);
  if (result != TC_SCP_OK)
    return result;
  if (output.capacity < total)
    return TC_SCP_LIMIT;

  tc_scp_aes_session_keys(session, &keys);
  if (encrypt) {
    result = scp_aes_encrypt((TC_bytes){keys.encryption.data, keys.key_length},
                             session->command_counter, 1, response_data, output, &data_length);
    if (result != TC_SCP_OK)
      return result;
  } else if (data_length != 0) {
    memcpy(output.data, response_data.data, data_length);
  }
  if (mac_length != 0) {
    result = scp_aes_response_mac(
        (TC_bytes){keys.response_mac.data, keys.key_length}, (TC_SCP03_mode)session->mode,
        (TC_bytes){session->chaining_value, sizeof session->chaining_value},
        (TC_bytes){output.data, data_length}, status_word,
        (TC_buffer){output.data + data_length, mac_length});
    if (result != TC_SCP_OK) {
      TC_secure_zero(output.data, data_length);
      return result;
    }
  }
  *written = data_length + mac_length;
  session->pending_response = 0;
  return TC_SCP_OK;
}
#endif

#endif
