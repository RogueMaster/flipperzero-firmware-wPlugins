/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include <string.h>
#include "scp_tdea_internal.h"

#if TC_SCP_ENABLE_01
TC_SCP_result TC_SCP01_implementation_check(uint8_t implementation)
{
  return implementation == 0x05 || implementation == 0x15 ? TC_SCP_OK : TC_SCP_UNSUPPORTED;
}

TC_SCP_result TC_SCP01_session_init(TC_SCP01_session* session,
                                    const TC_SCP01_session_request* request,
                                    TC_SCP_TDEA_workspace* workspace)
{
  TC_SCP_result result;
  if (session == NULL || request == NULL || workspace == NULL ||
      (request->role != TC_SCP_ROLE_HOST && request->role != TC_SCP_ROLE_CARD))
    return TC_SCP_ARGUMENT;
#if !TC_SCP01_ENABLE_HOST
  if (request->role == TC_SCP_ROLE_HOST)
    return TC_SCP_UNSUPPORTED;
#endif
#if !TC_SCP01_ENABLE_CARD
  if (request->role == TC_SCP_ROLE_CARD)
    return TC_SCP_UNSUPPORTED;
#endif
  result = TC_SCP01_implementation_check(request->implementation);
  if (result != TC_SCP_OK)
    return result;
  const TC_bytes inputs[] = {{(const uint8_t*)request, sizeof *request},
                             request->static_encryption,
                             request->static_mac,
                             request->host_challenge,
                             request->card_challenge};
  if (!tc_scp_tdea_storage_disjoint(session, sizeof *session, workspace, inputs,
                                    sizeof inputs / sizeof inputs[0]))
    return TC_SCP_ARGUMENT;
  if (session->workspace != NULL && session->workspace != workspace)
    return TC_SCP_ARGUMENT;
  TC_secure_zero(session, sizeof *session);
  session->workspace = workspace;
  result = TC_SCP01_session_keys_derive(workspace, request->static_encryption, request->static_mac,
                                        request->host_challenge, request->card_challenge,
                                        &session->keys);
  const TC_bytes encryption = {session->keys.encryption, sizeof session->keys.encryption};
  if (result == TC_SCP_OK)
    result =
        tc_scp01_cryptogram(workspace, encryption, request->host_challenge, request->card_challenge,
                            (TC_buffer){session->card_cryptogram, 8}, 0);
  if (result == TC_SCP_OK)
    result =
        tc_scp01_cryptogram(workspace, encryption, request->host_challenge, request->card_challenge,
                            (TC_buffer){session->host_cryptogram, 8}, 1);
  if (result != TC_SCP_OK) {
    TC_SCP01_session_clear(session);
    return result;
  }
  session->implementation = request->implementation;
  session->role = (uint8_t)request->role;
  session->state = TC_SCP_SESSION_INITIALIZED;
  session->first_command = 1;
  return TC_SCP_OK;
}

static void activate(TC_SCP01_session* session)
{
  tc_scp_tdea_activate(&session->first_command, &session->state, session->card_cryptogram,
                       session->host_cryptogram);
}

#if TC_SCP01_ENABLE_HOST
TC_SCP_result TC_SCP01_session_authenticate_peer(TC_SCP01_session* session,
                                                 TC_bytes card_cryptogram)
{
  if (session == NULL || !tc_scp_span_is(card_cryptogram, 8))
    return TC_SCP_ARGUMENT;
  if (session->role != TC_SCP_ROLE_HOST || session->state != TC_SCP_SESSION_INITIALIZED)
    return TC_SCP_INVALID;
  const TC_SCP_result result =
      tc_scp_tdea_verify_peer(session, sizeof *session, session->workspace,
                              session->card_cryptogram, card_cryptogram, &session->state);
  if (result == TC_SCP_INVALID)
    TC_SCP01_session_abort(session);
  return result;
}

TC_SCP_result TC_SCP01_host_external_command(TC_SCP01_session* session, uint8_t cla,
                                             uint8_t security_level, TC_buffer output,
                                             TC_SCP_command* command)
{
  if (session == NULL || command == NULL || !tc_scp_external_cla(cla, 0))
    return TC_SCP_ARGUMENT;
  if (session->role != TC_SCP_ROLE_HOST || session->state != TC_SCP_SESSION_PEER_AUTHENTICATED ||
      !tc_scp_level_valid(security_level, 0))
    return TC_SCP_INVALID;
  const TC_bytes writes[] = {{output.data, output.capacity},
                             {(const uint8_t*)command, sizeof *command}};
  if (!tc_scp_tdea_io_disjoint(session, sizeof *session, session->workspace, writes, 2, NULL, 0))
    return TC_SCP_ARGUMENT;
  if (output.capacity < 16)
    return TC_SCP_LIMIT;

  const TC_SCP_command auth = {cla, 0x82, security_level, 0, {session->host_cryptogram, 8}};
  const TC_SCP_result result =
      tc_scp_external_build(session->workspace, (TC_bytes){session->keys.command_mac, 16}, auth, 0,
                            output, session->command_icv, command);
  if (result != TC_SCP_OK) {
    TC_SCP01_session_abort(session);
    return result;
  }
  session->security_level = security_level;
  session->state = TC_SCP_SESSION_RESPONSE_PENDING;
  return TC_SCP_OK;
}

TC_SCP_result TC_SCP01_host_external_finish(TC_SCP01_session* session, uint16_t status_word)
{
  if (session == NULL)
    return TC_SCP_ARGUMENT;
  const tc_scp_external_action action = tc_scp_external_result(
      session->role, session->state == TC_SCP_SESSION_RESPONSE_PENDING, status_word);
  if (action == TC_SCP_EXTERNAL_UNEXPECTED)
    return TC_SCP_INVALID;
  if (action == TC_SCP_EXTERNAL_ABORT) {
    TC_SCP01_session_abort(session);
    return TC_SCP_INVALID;
  }
  activate(session);
  return TC_SCP_OK;
}
#endif

#if TC_SCP01_ENABLE_CARD
TC_SCP_result TC_SCP01_card_session_cryptogram(const TC_SCP01_session* session, TC_buffer output)
{
  if (session == NULL)
    return TC_SCP_ARGUMENT;
  if (session->role != TC_SCP_ROLE_CARD || session->state != TC_SCP_SESSION_INITIALIZED)
    return TC_SCP_INVALID;
  const TC_bytes write = {output.data, output.capacity};
  if (!tc_scp_tdea_storage_disjoint(session, sizeof *session, session->workspace, &write, 1))
    return TC_SCP_ARGUMENT;
  if (output.capacity < 8)
    return TC_SCP_LIMIT;
  memcpy(output.data, session->card_cryptogram, 8);
  return TC_SCP_OK;
}

TC_SCP_result TC_SCP01_card_external_accept(TC_SCP01_session* session, TC_SCP_command command)
{
  if (session == NULL)
    return TC_SCP_ARGUMENT;
  if (session->role != TC_SCP_ROLE_CARD || session->state != TC_SCP_SESSION_INITIALIZED)
    return TC_SCP_INVALID;
  if (!tc_scp_tdea_storage_disjoint(session, sizeof *session, session->workspace, &command.data, 1))
    return TC_SCP_ARGUMENT;
  TC_SCP_result result = TC_SCP_INVALID;
  if (tc_scp_external_cla(command.cla, 0) && tc_scp_level_valid(command.p1, 0)) {
    result = tc_scp_external_check(session->workspace, (TC_bytes){session->keys.command_mac, 16},
                                   command, 0, session->host_cryptogram, session->command_icv);
  }
  if (result != TC_SCP_OK) {
    TC_SCP01_session_abort(session);
    return result;
  }
  session->security_level = command.p1;
  activate(session);
  return TC_SCP_OK;
}
#endif

static TC_SCP_result command_mac(TC_SCP01_session* session, TC_SCP_command command,
                                 size_t wire_length, uint8_t tag[8])
{
  return tc_scp_command_mac(
      session->workspace, (TC_bytes){session->keys.command_mac, 16}, session->command_icv, command,
      0, !session->first_command && (session->implementation == 0x15), 0, wire_length, tag);
}

#if TC_SCP01_ENABLE_HOST
TC_SCP_result TC_SCP01_command_protect(TC_SCP01_session* session, TC_SCP_command command,
                                       TC_buffer output, size_t* written)
{
  uint8_t tag[8];
  size_t encrypted = command.data.length;
  TC_SCP_result result;
  if (session == NULL || written == NULL || session->role != TC_SCP_ROLE_HOST ||
      session->state != TC_SCP_SESSION_ACTIVE)
    return TC_SCP_ARGUMENT;
  const TC_bytes outputs[] = {{output.data, output.capacity},
                              {(const uint8_t*)written, sizeof *written}};
  if (!tc_scp_tdea_io_disjoint(session, sizeof *session, session->workspace, outputs, 2,
                               &command.data, 1))
    return TC_SCP_ARGUMENT;
  if (!(session->security_level & TC_SCP_SECURITY_C_MAC))
    return TC_SCP_UNSUPPORTED;
  if (command.data.length > UINT8_MAX - 8u)
    return TC_SCP_LIMIT;
  const int encrypt =
      command.data.length && (session->security_level & TC_SCP_SECURITY_C_ENCRYPTION);
  if (encrypt)
    encrypted = (command.data.length + 8u) & ~(size_t)7u;
  if (encrypted > UINT8_MAX - 8u)
    return TC_SCP_LIMIT;
  result = tc_scp_output_check(output, 5 + encrypted + 8);
  if (result != TC_SCP_OK)
    return result;
  result = command_mac(session, command, 0, tag);
  if (result == TC_SCP_OK && encrypt &&
      tc_scp_key_load(session->workspace, (TC_bytes){session->keys.encryption, 16}) != TC_OK)
    result = TC_SCP_ERROR;
  if (result != TC_SCP_OK) {
    TC_secure_zero(session->workspace, sizeof *session->workspace);
    TC_secure_zero(tag, sizeof tag);
    return result;
  }
  output.data[0] = tc_scp_wire_cla(command.cla);
  output.data[1] = command.ins;
  output.data[2] = command.p1;
  output.data[3] = command.p2;
  if (encrypt) {
    output.data[5] = (uint8_t)command.data.length;
    memmove(output.data + 6, command.data.data, command.data.length);
    if (encrypted > command.data.length + 1) {
      output.data[6 + command.data.length] = 0x80;
      memset(output.data + 7 + command.data.length, 0, encrypted - command.data.length - 2);
    }
    if (tc_scp_tdea_cbc_encrypt(session->workspace, output.data + 5, encrypted) != TC_OK) {
      TC_secure_zero(output.data, 5u + encrypted + 8u);
      TC_secure_zero(session->workspace, sizeof *session->workspace);
      TC_secure_zero(tag, sizeof tag);
      return TC_SCP_ERROR;
    }
  } else if (command.data.length) {
    memcpy(output.data + 5, command.data.data, command.data.length);
  }
  output.data[4] = (uint8_t)(encrypted + 8);
  memcpy(output.data + 5 + encrypted, tag, 8);
  memcpy(session->command_icv, tag, 8);
  session->first_command = 0;
  *written = 5 + encrypted + 8;
  TC_secure_zero(tag, sizeof tag);
  TC_secure_zero(session->workspace, sizeof *session->workspace);
  return TC_SCP_OK;
}
#endif

#if TC_SCP01_ENABLE_CARD
TC_SCP_result TC_SCP01_command_unprotect(TC_SCP01_session* session, TC_bytes input, TC_buffer clear,
                                         TC_SCP_command* command)
{
  uint8_t tag[8];
  if (session == NULL || command == NULL || session->role != TC_SCP_ROLE_CARD ||
      session->state != TC_SCP_SESSION_ACTIVE)
    return TC_SCP_ARGUMENT;
  const TC_bytes outputs[] = {{clear.data, clear.capacity},
                              {(const uint8_t*)command, sizeof *command}};
  if (!tc_scp_tdea_io_disjoint(session, sizeof *session, session->workspace, outputs, 2, &input, 1))
    return TC_SCP_ARGUMENT;
  if (!(session->security_level & TC_SCP_SECURITY_C_MAC))
    return TC_SCP_UNSUPPORTED;
  if (input.length < 13 || input.data[4] != input.length - 5 ||
      input.data[0] != tc_scp_wire_cla(input.data[0])) {
    TC_SCP01_session_abort(session);
    return TC_SCP_INVALID;
  }
  const size_t wire_length = input.length - 13;
  const int encrypted =
      (session->security_level & TC_SCP_SECURITY_C_ENCRYPTION) && wire_length != 0;
  if (encrypted && (!wire_length || wire_length % 8)) {
    TC_SCP01_session_abort(session);
    return TC_SCP_INVALID;
  }
  TC_SCP_result result = tc_scp_output_check(clear, wire_length);
  if (result != TC_SCP_OK)
    return result;

  uint8_t* staged = session->workspace->scratch + 5;
  if (wire_length != 0)
    memcpy(staged, input.data + 5, wire_length);
  size_t data_length = wire_length;
  int padding_valid = 1;
  if (encrypted) {
    if (tc_scp_key_load(session->workspace, (TC_bytes){session->keys.encryption, 16}) != TC_OK) {
      TC_SCP01_session_abort(session);
      return TC_SCP_ERROR;
    }
    if (tc_scp_tdea_cbc_decrypt(session->workspace, staged, wire_length) != TC_OK) {
      TC_SCP01_session_abort(session);
      return TC_SCP_ERROR;
    }
    padding_valid = tc_scp01_clear_length(staged, wire_length, &data_length);
    memmove(staged, staged + 1, wire_length - 1u);
    staged[wire_length - 1u] = 0;
  }
  TC_SCP_command candidate = {tc_scp_clear_cla(input.data[0]),
                              input.data[1],
                              input.data[2],
                              input.data[3],
                              {staged, data_length}};
  result = command_mac(session, candidate, encrypted ? wire_length : 0, tag);
  if (result == TC_SCP_OK) {
    const int mac_valid =
        tc_scp_compare(tag, (TC_bytes){input.data + input.length - 8, 8}) == TC_SCP_OK;
    if (!(padding_valid & mac_valid))
      result = TC_SCP_INVALID;
  }
  if (result != TC_SCP_OK) {
    TC_SCP01_session_abort(session);
  } else {
    memcpy(session->command_icv, tag, sizeof tag);
    session->first_command = 0;
    if (data_length != 0)
      memcpy(clear.data, staged, data_length);
    candidate.data.data = clear.data;
    *command = candidate;
    TC_secure_zero(session->workspace, sizeof *session->workspace);
  }
  TC_secure_zero(tag, sizeof tag);
  return result;
}

#endif

void TC_SCP01_session_abort(TC_SCP01_session* session)
{
  if (session != NULL) {
    TC_secure_zero(&session->keys, sizeof session->keys);
    TC_secure_zero(session->card_cryptogram, sizeof session->card_cryptogram);
    TC_secure_zero(session->host_cryptogram, sizeof session->host_cryptogram);
    TC_secure_zero(session->command_icv, sizeof session->command_icv);
    if (session->workspace != NULL)
      TC_secure_zero(session->workspace, sizeof *session->workspace);
    session->security_level = 0;
    session->state = TC_SCP_SESSION_ABORTED;
  }
}
void TC_SCP01_session_clear(TC_SCP01_session* session)
{
  if (session != NULL) {
    if (session->workspace != NULL)
      TC_secure_zero(session->workspace, sizeof *session->workspace);
    TC_secure_zero(session, sizeof *session);
  }
}
#endif
