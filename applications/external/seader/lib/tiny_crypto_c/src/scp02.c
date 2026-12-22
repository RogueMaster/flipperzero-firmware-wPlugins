/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include <string.h>
#include "mac_core_internal.h"
#include "iso9797_internal.h"
#include "scp_tdea_internal.h"

#if TC_SCP_ENABLE_02
TC_SCP_result TC_SCP02_implementation_check(uint8_t i)
{
  int explicit_mode;
  if (i & 0x80u)
    return TC_SCP_UNSUPPORTED;
  explicit_mode = (i & 0x04u) != 0;
  if (explicit_mode && (i & 0x08u))
    return TC_SCP_UNSUPPORTED;
  if (!explicit_mode && ((i & 0x0au) != 0x0au || (i & 0x40u)))
    return TC_SCP_UNSUPPORTED;
  return TC_SCP_OK;
}

enum { RMAC_DISABLED, RMAC_BEGIN, RMAC_EXPLICIT };

static int usable_aid(TC_bytes aid)
{
  return aid.length >= 5 && aid.length <= 16 && tc_scp_span_is(aid, aid.length);
}

static TC_SCP_result aid_mac(TC_SCP_TDEA_workspace* workspace, TC_bytes key, TC_bytes aid,
                             uint8_t tag[8])
{
  size_t length;
  if (tc_scp_pad80(aid, (TC_buffer){workspace->scratch, sizeof workspace->scratch}, 0, &length) !=
          TC_OK ||
      tc_scp_key_load(workspace, key) != TC_OK ||
      tc_scp_retail_mac(workspace, (TC_bytes){workspace->scratch, length}, (uint8_t[8]){0}, tag) !=
          TC_OK)
    return TC_SCP_ERROR;
  return TC_SCP_OK;
}

#if TC_SCP02_ENABLE_CARD
TC_SCP_result TC_SCP02_pseudorandom_challenge(TC_SCP_TDEA_workspace* workspace, TC_bytes key,
                                              TC_bytes aid, TC_buffer challenge)
{
  uint8_t tag[8];
  TC_SCP_result result;
  if (workspace == NULL || !tc_scp_span_is(key, 16) || !usable_aid(aid))
    return TC_SCP_ARGUMENT;
  result = tc_scp_output_check(challenge, 6);
  if (result != TC_SCP_OK)
    return result;
  if (!tc_scp_disjoint(workspace, sizeof *workspace, key) ||
      !tc_scp_disjoint(workspace, sizeof *workspace, aid) ||
      !tc_scp_disjoint(workspace, sizeof *workspace, (TC_bytes){challenge.data, 6}) ||
      !tc_scp_disjoint(challenge.data, 6, key) || !tc_scp_disjoint(challenge.data, 6, aid))
    return TC_SCP_ARGUMENT;
  result = aid_mac(workspace, key, aid, tag);
  if (result == TC_SCP_OK)
    memcpy(challenge.data, tag, 6);
  TC_secure_zero(workspace, sizeof *workspace);
  TC_secure_zero(tag, sizeof tag);
  return result;
}
#endif

TC_SCP_result TC_SCP02_session_init(TC_SCP02_session* session,
                                    const TC_SCP02_session_request* request,
                                    TC_SCP_TDEA_workspace* workspace)
{
  TC_SCP_result result;
  uint8_t next_counter[2];
  if (session == NULL || request == NULL || workspace == NULL ||
      (request->role != TC_SCP_ROLE_HOST && request->role != TC_SCP_ROLE_CARD))
    return TC_SCP_ARGUMENT;
#if !TC_SCP02_ENABLE_HOST
  if (request->role == TC_SCP_ROLE_HOST)
    return TC_SCP_UNSUPPORTED;
#endif
#if !TC_SCP02_ENABLE_CARD
  if (request->role == TC_SCP_ROLE_CARD)
    return TC_SCP_UNSUPPORTED;
#endif
  result = TC_SCP02_implementation_check(request->implementation);
  if (result != TC_SCP_OK)
    return result;
  const int implicit = !(request->implementation & 0x04u);
  if (!tc_scp_span_is(request->sequence_counter, 2) ||
      (implicit && !usable_aid(request->application_aid)) ||
      (!implicit && (!tc_scp_span_is(request->host_challenge, 8) ||
                     !tc_scp_span_is(request->card_challenge, 6))))
    return TC_SCP_ARGUMENT;
  if (implicit && request->sequence_counter.data[0] == 0xffu &&
      request->sequence_counter.data[1] == 0xffu)
    return TC_SCP_LIMIT;
  const TC_bytes inputs[] = {{(const uint8_t*)request, sizeof *request},
                             request->static_encryption,
                             request->static_mac,
                             request->static_data_encryption,
                             request->sequence_counter,
                             request->application_aid,
                             request->host_challenge,
                             request->card_challenge};
  if (!tc_scp_tdea_storage_disjoint(session, sizeof *session, workspace, inputs,
                                    sizeof inputs / sizeof inputs[0]))
    return TC_SCP_ARGUMENT;
  if (session->workspace != NULL && session->workspace != workspace)
    return TC_SCP_ARGUMENT;
  TC_secure_zero(session, sizeof *session);
  session->workspace = workspace;
  TC_bytes response_counter = request->sequence_counter;
  if (implicit) {
    next_counter[0] = request->sequence_counter.data[0];
    next_counter[1] = (uint8_t)(request->sequence_counter.data[1] + 1u);
    if (next_counter[1] == 0)
      ++next_counter[0];
    response_counter = (TC_bytes){next_counter, sizeof next_counter};
  }
  result = tc_scp02_session_keys_derive_for_counters(
      workspace, request->static_encryption, request->static_mac, request->static_data_encryption,
      request->sequence_counter, response_counter, &session->keys);
  if (result == TC_SCP_OK && implicit)
    result = aid_mac(workspace, (TC_bytes){session->keys.command_mac, 16}, request->application_aid,
                     session->command_icv);
  if (result == TC_SCP_OK && implicit)
    result = aid_mac(workspace, (TC_bytes){session->keys.response_mac, 16},
                     request->application_aid, session->initial_response_icv);
  const TC_bytes encryption = {session->keys.encryption, sizeof session->keys.encryption};
  if (result == TC_SCP_OK && !implicit)
    result = tc_scp02_cryptogram(workspace, encryption, request->host_challenge,
                                 request->sequence_counter, request->card_challenge,
                                 (TC_buffer){session->card_cryptogram, 8}, 0);
  if (result == TC_SCP_OK && !implicit)
    result = tc_scp02_cryptogram(workspace, encryption, request->host_challenge,
                                 request->sequence_counter, request->card_challenge,
                                 (TC_buffer){session->host_cryptogram, 8}, 1);
  TC_secure_zero(workspace, sizeof *workspace);
  if (result != TC_SCP_OK) {
    TC_SCP02_session_clear(session);
    return result;
  }
  session->implementation = request->implementation;
  session->role = (uint8_t)request->role;
  session->first_command = 1;
  session->state = TC_SCP_SESSION_INITIALIZED;
  if (implicit) {
    memcpy(session->response_icv, session->initial_response_icv, sizeof session->response_icv);
    session->security_level = TC_SCP_SECURITY_C_MAC;
    session->state = TC_SCP_SESSION_ACTIVE;
  }
  return TC_SCP_OK;
}

static unsigned external_mac_options(const TC_SCP02_session* session)
{
  return TC_SCP_EXTERNAL_RETAIL |
         ((session->implementation & 2u) ? TC_SCP_EXTERNAL_UNMODIFIED : 0u);
}

static void activate(TC_SCP02_session* session)
{
  memcpy(session->response_icv, session->command_icv, sizeof session->response_icv);
  memcpy(session->initial_response_icv, session->command_icv, sizeof session->initial_response_icv);
  session->rmac_active =
      (session->security_level & TC_SCP_SECURITY_R_MAC) ? RMAC_EXPLICIT : RMAC_DISABLED;
  tc_scp_tdea_activate(&session->first_command, &session->state, session->card_cryptogram,
                       session->host_cryptogram);
}

#if TC_SCP02_ENABLE_HOST
TC_SCP_result TC_SCP02_session_authenticate_peer(TC_SCP02_session* session,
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
    TC_SCP02_session_abort(session);
  return result;
}

TC_SCP_result TC_SCP02_host_external_command(TC_SCP02_session* session, uint8_t cla,
                                             uint8_t security_level, TC_buffer output,
                                             TC_SCP_command* command)
{
  if (session == NULL || command == NULL || !tc_scp_external_cla(cla, 1))
    return TC_SCP_ARGUMENT;
  if (session->role != TC_SCP_ROLE_HOST || session->state != TC_SCP_SESSION_PEER_AUTHENTICATED ||
      !tc_scp_level_valid(security_level, (session->implementation & 0x20u) != 0))
    return TC_SCP_INVALID;
  const TC_bytes writes[] = {{output.data, output.capacity},
                             {(const uint8_t*)command, sizeof *command}};
  if (!tc_scp_tdea_io_disjoint(session, sizeof *session, session->workspace, writes, 2, NULL, 0))
    return TC_SCP_ARGUMENT;
  if (output.capacity < 16)
    return TC_SCP_LIMIT;

  const TC_SCP_command auth = {cla, 0x82, security_level, 0, {session->host_cryptogram, 8}};
  const TC_SCP_result result =
      tc_scp_external_build(session->workspace, (TC_bytes){session->keys.command_mac, 16}, auth,
                            external_mac_options(session), output, session->command_icv, command);
  if (result != TC_SCP_OK) {
    TC_SCP02_session_abort(session);
    return result;
  }
  session->security_level = security_level;
  session->state = TC_SCP_SESSION_RESPONSE_PENDING;
  return TC_SCP_OK;
}

TC_SCP_result TC_SCP02_host_external_finish(TC_SCP02_session* session, uint16_t status_word)
{
  if (session == NULL)
    return TC_SCP_ARGUMENT;
  const tc_scp_external_action action = tc_scp_external_result(
      session->role, session->state == TC_SCP_SESSION_RESPONSE_PENDING, status_word);
  if (action == TC_SCP_EXTERNAL_UNEXPECTED)
    return TC_SCP_INVALID;
  if (action == TC_SCP_EXTERNAL_ABORT) {
    TC_SCP02_session_abort(session);
    return TC_SCP_INVALID;
  }
  activate(session);
  return TC_SCP_OK;
}
#endif

#if TC_SCP02_ENABLE_CARD
TC_SCP_result TC_SCP02_card_session_cryptogram(const TC_SCP02_session* session, TC_buffer output)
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

TC_SCP_result TC_SCP02_card_external_accept(TC_SCP02_session* session, TC_SCP_command command)
{
  if (session == NULL)
    return TC_SCP_ARGUMENT;
  if (session->role != TC_SCP_ROLE_CARD || session->state != TC_SCP_SESSION_INITIALIZED)
    return TC_SCP_INVALID;
  if (!tc_scp_tdea_storage_disjoint(session, sizeof *session, session->workspace, &command.data, 1))
    return TC_SCP_ARGUMENT;
  TC_SCP_result result = TC_SCP_INVALID;
  if (tc_scp_external_cla(command.cla, 1) &&
      tc_scp_level_valid(command.p1, (session->implementation & 0x20u) != 0)) {
    result = tc_scp_external_check(session->workspace, (TC_bytes){session->keys.command_mac, 16},
                                   command, external_mac_options(session), session->host_cryptogram,
                                   session->command_icv);
  }
  if (result != TC_SCP_OK) {
    TC_SCP02_session_abort(session);
    return result;
  }
  session->security_level = command.p1;
  activate(session);
  return TC_SCP_OK;
}
#endif

static TC_SCP_result command_mac(TC_SCP02_session* session, TC_SCP_command command,
                                 size_t wire_length, uint8_t tag[8])
{
  return tc_scp_command_mac(session->workspace, (TC_bytes){session->keys.command_mac, 16},
                            session->command_icv, command, 1,
                            !session->first_command && (session->implementation & 0x10u),
                            (session->implementation & 2u) != 0, wire_length, tag);
}

#if TC_SCP02_ENABLE_HOST
TC_SCP_result TC_SCP02_command_protect(TC_SCP02_session* session, TC_SCP_command command,
                                       TC_buffer output, size_t* written)
{
  uint8_t tag[8];
  size_t wire_data = command.data.length, padded;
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
  const int confidential =
      command.data.length != 0 && (session->security_level & TC_SCP_SECURITY_C_ENCRYPTION) != 0;
  if (confidential)
    wire_data = (command.data.length + 8u) & ~(size_t)7u;
  if (wire_data > UINT8_MAX - 8u)
    return TC_SCP_LIMIT;
  result = tc_scp_output_check(output, 5 + wire_data + 8);
  if (result != TC_SCP_OK)
    return result;
  result = command_mac(session, command, 0, tag);
  if (result == TC_SCP_OK && confidential &&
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
  output.data[4] = (uint8_t)(wire_data + 8);
  if (confidential) {
    (void)tc_scp_pad80(command.data, (TC_buffer){output.data + 5, wire_data}, 0, &padded);
    if (tc_scp_tdea_cbc_encrypt(session->workspace, output.data + 5, padded) != TC_OK) {
      TC_secure_zero(output.data, 5u + wire_data + 8u);
      TC_secure_zero(session->workspace, sizeof *session->workspace);
      TC_secure_zero(tag, sizeof tag);
      return TC_SCP_ERROR;
    }
  } else if (command.data.length) {
    memcpy(output.data + 5, command.data.data, command.data.length);
  }
  memcpy(output.data + 5 + wire_data, tag, 8);
  memcpy(session->command_icv, tag, 8);
  session->first_command = 0;
  *written = 5 + wire_data + 8;
  TC_secure_zero(tag, sizeof tag);
  TC_secure_zero(session->workspace, sizeof *session->workspace);
  return TC_SCP_OK;
}
#endif

#if TC_SCP02_ENABLE_CARD
TC_SCP_result TC_SCP02_command_unprotect(TC_SCP02_session* session, TC_bytes input, TC_buffer clear,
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
    TC_SCP02_session_abort(session);
    return TC_SCP_INVALID;
  }
  const size_t wire_length = input.length - 13;
  const int encrypted =
      wire_length != 0 && (session->security_level & TC_SCP_SECURITY_C_ENCRYPTION) != 0;
  if (encrypted && wire_length % 8) {
    TC_SCP02_session_abort(session);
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
      TC_SCP02_session_abort(session);
      return TC_SCP_ERROR;
    }
    if (tc_scp_tdea_cbc_decrypt(session->workspace, staged, wire_length) != TC_OK) {
      TC_SCP02_session_abort(session);
      return TC_SCP_ERROR;
    }
    size_t padding;
    padding_valid = (int)tc_internal_iso9797_pad80_scan(staged + wire_length - 8u, 8u, &padding);
    data_length = wire_length - padding;
    padding_valid &= data_length != 0;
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
    TC_SCP02_session_abort(session);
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

static int response_carries_data(uint16_t sw)
{
  const uint8_t sw1 = (uint8_t)(sw >> 8);
  return sw == 0x9000u || sw1 == 0x61u || sw1 == 0x62u || sw1 == 0x63u;
}

static TC_SCP_result response_mac(TC_SCP02_session* session, TC_SCP_command command, TC_bytes data,
                                  uint16_t sw, uint8_t tag[8])
{
  const int carries_data = response_carries_data(sw);
  if (!tc_scp_span_is(command.data, command.data.length) || !tc_scp_span_is(data, data.length))
    return TC_SCP_ARGUMENT;
  if (command.data.length > UINT8_MAX || data.length > UINT8_MAX)
    return TC_SCP_LIMIT;
  if (tc_scp_key_load(session->workspace, (TC_bytes){session->keys.response_mac, 16}) != TC_OK)
    return TC_SCP_ERROR;

  const uint8_t header[] = {tc_scp_mac_cla(command.cla, 0), command.ins, command.p1, command.p2,
                            (uint8_t)command.data.length};
  const uint8_t response_length = carries_data ? (uint8_t)data.length : 0;
  const uint8_t status_word[] = {(uint8_t)(sw >> 8), (uint8_t)sw};
  const TC_bytes parts[] = {{header, sizeof header},
                            command.data,
                            {&response_length, 1},
                            {data.data, response_length},
                            {status_word, sizeof status_word}};
  const TC_DES_key_bundle* bundle = &session->workspace->key;
  const TC_DES_round_key* schedule = bundle->schedule;
  const tc_des_block_key key = {schedule, 0};
  const tc_block_cipher cipher = tc_des_block_cipher(&key);
  uint8_t block[8];
  uint8_t used = 0;
  TC_status status = TC_OK;
  memcpy(tag, session->response_icv, 8);
  for (size_t i = 0; i < sizeof parts / sizeof parts[0] && status == TC_OK; ++i)
    status = tc_mac_cbc_update(&cipher, tag, block, &used, parts[i].data, parts[i].length, 0);
  if (status == TC_OK) {
    size_t padded;
    status = tc_scp_pad80((TC_bytes){NULL, 0}, (TC_buffer){block, sizeof block}, used, &padded);
    if (status == TC_OK)
      status = tc_mac_cbc_block(&cipher, tag, block);
  }
  if (status == TC_OK)
    tc_des_retail_mac_finish(schedule, schedule, tag);
  TC_secure_zero(block, sizeof block);
  return status == TC_OK ? TC_SCP_OK : TC_SCP_ERROR;
}

#if TC_SCP02_ENABLE_CARD
TC_SCP_result TC_SCP02_response_protect(TC_SCP02_session* session, TC_SCP_command command,
                                        TC_bytes data, uint16_t sw, TC_buffer output,
                                        size_t* written)
{
  uint8_t tag[8];
  TC_SCP_result result;
  if (session == NULL || written == NULL || session->role != TC_SCP_ROLE_CARD ||
      !session->rmac_active || session->state != TC_SCP_SESSION_ACTIVE)
    return TC_SCP_ARGUMENT;
  const TC_bytes inputs[] = {command.data, data};
  const TC_bytes outputs[] = {{output.data, output.capacity},
                              {(const uint8_t*)written, sizeof *written}};
  if (!tc_scp_tdea_io_disjoint(session, sizeof *session, session->workspace, outputs, 2, inputs, 2))
    return TC_SCP_ARGUMENT;
  if (!response_carries_data(sw) && data.length != 0)
    return TC_SCP_ARGUMENT;
  if (data.length > UINT8_MAX)
    return TC_SCP_LIMIT;
  result = tc_scp_output_check(output, data.length + 10u);
  if (result != TC_SCP_OK)
    return result;
  result = response_mac(session, command, data, sw, tag);
  if (result == TC_SCP_OK) {
    if (data.length != 0)
      memcpy(output.data, data.data, data.length);
    memcpy(output.data + data.length, tag, sizeof tag);
    output.data[data.length + 8u] = (uint8_t)(sw >> 8);
    output.data[data.length + 9u] = (uint8_t)sw;
    memcpy(session->response_icv, tag, sizeof tag);
    *written = data.length + 10u;
  }
  TC_secure_zero(tag, sizeof tag);
  TC_secure_zero(session->workspace, sizeof *session->workspace);
  return result;
}
#endif

#if TC_SCP02_ENABLE_HOST
TC_SCP_result TC_SCP02_response_unprotect(TC_SCP02_session* session, TC_SCP_command command,
                                          TC_bytes input, TC_buffer clear, size_t* written,
                                          uint16_t* sw)
{
  uint8_t tag[8];
  if (session == NULL || written == NULL || sw == NULL || session->role != TC_SCP_ROLE_HOST ||
      session->state != TC_SCP_SESSION_ACTIVE || !session->rmac_active)
    return TC_SCP_ARGUMENT;
  const TC_bytes inputs[] = {command.data, input};
  const TC_bytes outputs[] = {{clear.data, clear.capacity},
                              {(const uint8_t*)written, sizeof *written},
                              {(const uint8_t*)sw, sizeof *sw}};
  if (!tc_scp_tdea_io_disjoint(session, sizeof *session, session->workspace, outputs, 3, inputs, 2))
    return TC_SCP_ARGUMENT;
  if (input.length < 10) {
    TC_SCP02_session_abort(session);
    return TC_SCP_INVALID;
  }
  const size_t data_length = input.length - 10;
  const uint16_t status = tc_internal_load_be16(input.data + input.length - 2);
  if (data_length > UINT8_MAX || (!response_carries_data(status) && data_length != 0)) {
    TC_SCP02_session_abort(session);
    return TC_SCP_INVALID;
  }
  TC_SCP_result result = tc_scp_output_check(clear, data_length);
  if (result != TC_SCP_OK)
    return result;
  result = response_mac(session, command, (TC_bytes){input.data, data_length}, status, tag);
  if (result == TC_SCP_OK)
    result = tc_scp_compare(tag, (TC_bytes){input.data + data_length, sizeof tag});
  if (result == TC_SCP_OK) {
    if (data_length != 0)
      memcpy(clear.data, input.data, data_length);
    memcpy(session->response_icv, tag, sizeof tag);
    *sw = status;
    *written = data_length;
    TC_secure_zero(session->workspace, sizeof *session->workspace);
  } else {
    TC_SCP02_session_abort(session);
  }
  TC_secure_zero(tag, sizeof tag);
  return result;
}
#endif

TC_SCP_result TC_SCP02_begin_rmac(TC_SCP02_session* session, TC_SCP_command command)
{
  if (session == NULL)
    return TC_SCP_ARGUMENT;
  if (!(session->implementation & 0x20u))
    return TC_SCP_UNSUPPORTED;
  if (session->state != TC_SCP_SESSION_ACTIVE || session->first_command ||
      session->rmac_active != RMAC_DISABLED)
    return TC_SCP_INVALID;
  if (!tc_scp_tdea_storage_disjoint(session, sizeof *session, session->workspace, &command.data, 1))
    return TC_SCP_ARGUMENT;
  if (command.ins != 0x7a || command.p2 != 0x01 || (command.p1 != 0 && command.p1 != 0x10) ||
      command.data.length < 1 || command.data.length > 25 ||
      command.data.data[0] != command.data.length - 1)
    return TC_SCP_INVALID;
  if (command.p1 == 0)
    return TC_SCP_UNSUPPORTED;
  memcpy(session->response_icv, session->initial_response_icv, sizeof session->response_icv);
  session->rmac_active = RMAC_BEGIN;
  session->security_level |= TC_SCP_SECURITY_R_MAC;
  return TC_SCP_OK;
}
#if TC_SCP02_ENABLE_HOST || TC_SCP02_ENABLE_CARD
static int end_rmac_ready(const TC_SCP02_session* session, TC_SCP_command command)
{
  return session->state == TC_SCP_SESSION_ACTIVE && session->rmac_active == RMAC_BEGIN &&
         command.ins == 0x78 && command.p1 == 0 && (command.p2 == 0x01 || command.p2 == 0x03) &&
         command.data.length == 0;
}

static void end_rmac_apply(TC_SCP02_session* session, uint8_t p2)
{
  if (p2 == 0x03) {
    session->rmac_active = RMAC_DISABLED;
    session->security_level &= (uint8_t)(UINT8_MAX ^ TC_SCP_SECURITY_R_MAC);
  }
}
#endif

#if TC_SCP02_ENABLE_CARD
TC_SCP_result TC_SCP02_card_end_rmac(TC_SCP02_session* session, TC_SCP_command command,
                                     TC_buffer current_rmac)
{
  if (session == NULL || session->role != TC_SCP_ROLE_CARD)
    return TC_SCP_ARGUMENT;
  if (!end_rmac_ready(session, command))
    return TC_SCP_INVALID;
  const TC_bytes output = {current_rmac.data, current_rmac.capacity};
  if (!tc_scp_tdea_io_disjoint(session, sizeof *session, session->workspace, &output, 1,
                               &command.data, 1))
    return TC_SCP_ARGUMENT;
  TC_SCP_result result = tc_scp_output_check(current_rmac, sizeof session->response_icv);
  if (result != TC_SCP_OK)
    return result;
  memcpy(current_rmac.data, session->response_icv, sizeof session->response_icv);
  end_rmac_apply(session, command.p2);
  return TC_SCP_OK;
}
#endif

#if TC_SCP02_ENABLE_HOST
TC_SCP_result TC_SCP02_host_end_rmac(TC_SCP02_session* session, TC_SCP_command command,
                                     uint16_t status_word, TC_bytes received_rmac)
{
  if (session == NULL || session->role != TC_SCP_ROLE_HOST)
    return TC_SCP_ARGUMENT;
  if (!end_rmac_ready(session, command))
    return TC_SCP_INVALID;
  const TC_bytes reads[] = {command.data, received_rmac};
  if (!tc_scp_tdea_storage_disjoint(session, sizeof *session, session->workspace, reads,
                                    sizeof reads / sizeof reads[0]))
    return TC_SCP_ARGUMENT;
  if (status_word != 0x9000 || tc_scp_compare(session->response_icv, received_rmac) != TC_SCP_OK) {
    TC_SCP02_session_abort(session);
    return TC_SCP_INVALID;
  }
  end_rmac_apply(session, command.p2);
  return TC_SCP_OK;
}
#endif

void TC_SCP02_session_abort(TC_SCP02_session* session)
{
  if (session != NULL) {
    TC_secure_zero(&session->keys, sizeof session->keys);
    TC_secure_zero(session->card_cryptogram, sizeof session->card_cryptogram);
    TC_secure_zero(session->host_cryptogram, sizeof session->host_cryptogram);
    TC_secure_zero(session->command_icv, sizeof session->command_icv);
    TC_secure_zero(session->response_icv, sizeof session->response_icv);
    TC_secure_zero(session->initial_response_icv, sizeof session->initial_response_icv);
    if (session->workspace != NULL)
      TC_secure_zero(session->workspace, sizeof *session->workspace);
    session->security_level = 0;
    session->rmac_active = RMAC_DISABLED;
    session->state = TC_SCP_SESSION_ABORTED;
  }
}
void TC_SCP02_session_clear(TC_SCP02_session* session)
{
  if (session != NULL) {
    if (session->workspace != NULL)
      TC_secure_zero(session->workspace, sizeof *session->workspace);
    TC_secure_zero(session, sizeof *session);
  }
}
#endif
