/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */

#ifndef TC_SCP_AES_COMMAND_INTERNAL_H
#define TC_SCP_AES_COMMAND_INTERNAL_H

/* Private to scp_aes_message.c. */
#if TC_AES_MESSAGING_HOST
static TC_SCP_result scp_aes_session_command_protect(uint32_t protocol, TC_buffer storage,
                                                     TC_SCP_command command, TC_buffer output,
                                                     TC_SCP_command* protected_command,
                                                     size_t* written)
{
  tc_scp_aes_session* session = tc_scp_aes_session_get(storage, protocol);
  TC_SCP03_session_keys keys;
  TC_SCP_result result;
  size_t data_length = command.data.length;
  uint8_t next_chaining[16];
  TC_SCP_command authenticated = command;
  if (session == NULL || protected_command == NULL || written == NULL)
    return TC_SCP_ARGUMENT;
  if (!tc_scp_aes_session_active(session, TC_SCP_ROLE_HOST) || session->pending_response)
    return TC_SCP_INVALID;
  if (!scp_aes_session_io_valid(
          session, command.data, output,
          (TC_bytes){(const uint8_t*)protected_command, sizeof *protected_command},
          (TC_bytes){(const uint8_t*)written, sizeof *written}))
    return TC_SCP_ARGUMENT;

  uint32_t next_counter = session->command_counter;
  const int encrypt = (session->security_level & TC_SCP_SECURITY_C_ENCRYPTION) != 0;
  const size_t mac_length = message_mac_length(session, 0);
  size_t total;
  result = protected_capacity(data_length, (unsigned)encrypt, mac_length, &total);
  if (result != TC_SCP_OK)
    return result;
  if (total > 255u)
    return TC_SCP_ARGUMENT;
  if (output.capacity < total)
    return TC_SCP_LIMIT;

  tc_scp_aes_session_keys(session, &keys);
  if (encrypt) {
    if (next_counter == UINT32_MAX) {
      tc_scp_aes_session_abort(protocol, storage);
      return TC_SCP_LIMIT;
    }
    ++next_counter;
    result = scp_aes_encrypt((TC_bytes){keys.encryption.data, keys.key_length}, next_counter, 0,
                             command.data, output, &data_length);
    if (result != TC_SCP_OK)
      return result;
  } else if (data_length != 0) {
    memcpy(output.data, command.data.data, data_length);
  }

  if (mac_length != 0) {
    authenticated.data = (TC_bytes){output.data, data_length};
    result = tc_scp_aes_command_mac(
        (TC_bytes){keys.command_mac.data, keys.key_length}, (TC_SCP03_mode)session->mode,
        (TC_bytes){session->chaining_value, sizeof session->chaining_value}, authenticated,
        (TC_buffer){output.data + data_length, mac_length},
        (TC_buffer){next_chaining, sizeof next_chaining});
    if (result != TC_SCP_OK) {
      TC_secure_zero(output.data, data_length);
      TC_secure_zero(next_chaining, sizeof next_chaining);
      return result;
    }
    memcpy(session->chaining_value, next_chaining, sizeof next_chaining);
    TC_secure_zero(next_chaining, sizeof next_chaining);
    command.cla |= scp_aes_secure_messaging_bit(command.cla);
  }
  command.data = (TC_bytes){output.data, total};
  *protected_command = command;
  *written = total;
  session->command_counter = next_counter;
  session->pending_response = (uint8_t)scp_aes_expects_response(session);
  return TC_SCP_OK;
}
#endif

#if TC_AES_MESSAGING_CARD
#if TC_SCP_ENABLE_11 && TC_SCP11_ENABLE_CARD
static int scp11c_command_permitted(const TC_SCP_command* command)
{
  if (command->ins == 0xd8 || command->ins == 0xf0)
    return 0; /* PUT KEY and SET STATUS are prohibited in SCP11c. */
  if (command->ins != 0xe4)
    return 1;

  /* DELETE must identify a card-content AID. Key selectors are forbidden. */
  TC_bytes fields = command->data;
  const TC_TLV_limits limits = {fields.length, fields.length, 1, 1};
  int has_aid = 0;
  while (fields.length != 0) {
    TC_TLV_element element;
    if (tc_tlv_read_definite(fields, TC_TLV_ISO7816, &limits, &element) != TC_TLV_OK ||
        tc_tlv_tag_is(&element, 0xd0) || tc_tlv_tag_is(&element, 0xd2))
      return 0;
    if (tc_tlv_tag_is(&element, 0x4f)) {
      if (element.value.length < 5 || element.value.length > 16)
        return 0;
      has_aid = 1;
    }
    fields.data += element.encoded.length;
    fields.length -= element.encoded.length;
  }
  return has_aid;
}
#endif

static TC_SCP_result scp_aes_session_command_unprotect(uint32_t protocol, TC_buffer storage,
                                                       TC_SCP_command protected_command,
                                                       TC_buffer clear_data,
                                                       TC_SCP_command* command)
{
  tc_scp_aes_session* session = tc_scp_aes_session_get(storage, protocol);
  TC_SCP03_session_keys keys;
  TC_SCP_result result;
  TC_SCP_command authenticated = protected_command;
  uint8_t expected[16], next_chaining[16];
  size_t copied = 0;
  if (session == NULL || command == NULL)
    return TC_SCP_ARGUMENT;
  if (!tc_scp_aes_session_active(session, TC_SCP_ROLE_CARD) || session->pending_response)
    return TC_SCP_INVALID;
  if (!scp_aes_session_io_valid(session, protected_command.data, clear_data,
                                (TC_bytes){(const uint8_t*)command, sizeof *command},
                                (TC_bytes){NULL, 0}))
    return TC_SCP_ARGUMENT;

  uint32_t next_counter = session->command_counter;
  size_t protected_length = protected_command.data.length;
  const size_t mac_length = message_mac_length(session, 0);
  /* SCP03 v1.2 §5.6 and Table 7-6: P1=00 authenticates the peers but leaves
   * commands plain. GPCS v2.3.1 Tables 11-11 and 11-12 reserve b6 in first
   * coding and use it for secure messaging in further coding. */
  if (mac_length == 0 &&
      (protocol != TC_SCP03_SESSION_MAGIC || session->security_level != TC_SCP_SECURITY_NONE))
    goto invalid;
  const uint8_t cla = protected_command.cla;
  const uint8_t mask = (cla & 0x40u) ? 0x20u : 0x2cu;
  const uint8_t messaging_bit = mac_length ? scp_aes_secure_messaging_bit(cla) : 0u;
  if (protected_length < mac_length || (cla & mask) != messaging_bit)
    goto invalid;
  protected_length -= mac_length;
  if (clear_data.capacity < protected_length)
    return TC_SCP_LIMIT;

  tc_scp_aes_session_keys(session, &keys);
  if (mac_length != 0) {
    authenticated.data.length = protected_length;
    result = tc_scp_aes_command_mac(
        (TC_bytes){keys.command_mac.data, keys.key_length}, (TC_SCP03_mode)session->mode,
        (TC_bytes){session->chaining_value, sizeof session->chaining_value}, authenticated,
        (TC_buffer){expected, mac_length}, (TC_buffer){next_chaining, sizeof next_chaining});
    if (result != TC_SCP_OK ||
        TC_ct_equal((TC_bytes){expected, mac_length},
                    (TC_bytes){protected_command.data.data + protected_length, mac_length}) !=
            TC_OK)
      goto invalid;
  }
  if (protected_length != 0) {
    memcpy(clear_data.data, protected_command.data.data, protected_length);
    copied = protected_length;
  }
  size_t clear_length = protected_length;
  if (session->security_level & TC_SCP_SECURITY_C_ENCRYPTION) {
    if (next_counter == UINT32_MAX)
      goto invalid;
    ++next_counter;
    result = scp_aes_decrypt((TC_bytes){keys.encryption.data, keys.key_length}, next_counter, 0,
                             (TC_buffer){clear_data.data, protected_length}, &clear_length);
    if (result != TC_SCP_OK)
      goto invalid;
  }
  if (mac_length != 0)
    protected_command.cla &= (uint8_t)~messaging_bit;
  protected_command.data = (TC_bytes){clear_data.data, clear_length};
#if TC_SCP_ENABLE_11 && TC_SCP11_ENABLE_CARD
  if ((session->scp11_variant == TC_SCP11_C && !scp11c_command_permitted(&protected_command)) ||
      (session->command_policy != NULL &&
       session->command_policy(session->policy_context, &protected_command) != TC_SCP_OK))
    goto invalid;
#endif
  *command = protected_command;
  if (mac_length != 0)
    memcpy(session->chaining_value, next_chaining, sizeof next_chaining);
  session->command_counter = next_counter;
  session->pending_response = (uint8_t)scp_aes_expects_response(session);
  TC_secure_zero(expected, sizeof expected);
  TC_secure_zero(next_chaining, sizeof next_chaining);
  return TC_SCP_OK;

invalid:
  TC_secure_zero(expected, sizeof expected);
  TC_secure_zero(next_chaining, sizeof next_chaining);
  if (copied != 0)
    TC_secure_zero(clear_data.data, copied);
  tc_scp_aes_session_abort(protocol, storage);
  return TC_SCP_INVALID;
}
#endif

#endif
