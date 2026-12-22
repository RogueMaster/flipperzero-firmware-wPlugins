/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */

/* SCP03 key derivation, mutual authentication and security-level changes. */
#include <string.h>
#include <tiny_crypto/aes_dynamic.h>
#include "scp_aes_message_internal.h"
#include "scp_buffer_internal.h"

#if TC_SCP_ENABLE_03
TC_SCP_result TC_SCP03_implementation_check(uint8_t implementation)
{
  if ((implementation & 0x8eu) != 0 || (implementation & 0x60u) == 0x40u)
    return TC_SCP_INVALID;
  if (((implementation & 0x01u) != 0 && !TC_SCP03_ENABLE_S16) ||
      ((implementation & 0x01u) == 0 && !TC_SCP03_ENABLE_S8))
    return TC_SCP_UNSUPPORTED;
  return TC_SCP_OK;
}

TC_SCP_result TC_SCP03_session_keys_init(TC_SCP03_session_keys* keys, TC_buffer encryption,
                                         TC_buffer command_mac, TC_buffer response_mac)
{
  if (keys == NULL || encryption.capacity != command_mac.capacity ||
      encryption.capacity != response_mac.capacity ||
      !TC_AES_WIDTH_ALLOWED(TC_SCP03_AES_MASK, encryption.capacity) ||
      !tc_internal_span_valid(encryption.data, encryption.capacity) ||
      !tc_internal_span_valid(command_mac.data, command_mac.capacity) ||
      !tc_internal_span_valid(response_mac.data, response_mac.capacity) ||
      !tc_scp_aes_buffers_disjoint(encryption, command_mac) ||
      !tc_scp_aes_buffers_disjoint(encryption, response_mac) ||
      !tc_scp_aes_buffers_disjoint(command_mac, response_mac))
    return TC_SCP_ARGUMENT;

  TC_secure_zero(encryption.data, encryption.capacity);
  TC_secure_zero(command_mac.data, command_mac.capacity);
  TC_secure_zero(response_mac.data, response_mac.capacity);
  keys->encryption = encryption;
  keys->command_mac = command_mac;
  keys->response_mac = response_mac;
  keys->key_length = encryption.capacity;
  return TC_SCP_OK;
}

/* Amendment D v1.2 section 4.1.5 places the one-byte counter after L.
 * This differs from the fixed input accepted by the generic KBKDF API. */
static TC_status scp03_kdf(TC_bytes key, uint8_t constant, uint16_t output_bits,
                           TC_bytes first_context, TC_bytes second_context, uint8_t* output,
                           size_t output_length)
{
  uint8_t input[48] = {0};
  uint8_t tag[16];
  size_t input_length;
  size_t written = 0;
  uint8_t counter = 1;

  if (first_context.length > sizeof input - 16u ||
      second_context.length > sizeof input - 16u - first_context.length)
    return TC_ERROR;
  input_length = 16u + first_context.length + second_context.length;
  input[11] = constant;
  input[13] = (uint8_t)(output_bits >> 8);
  input[14] = (uint8_t)output_bits;
  memcpy(input + 16, first_context.data, first_context.length);
  memcpy(input + 16 + first_context.length, second_context.data, second_context.length);
  while (written < output_length) {
    TC_AES_dynamic_CMAC cmac;
    size_t take = output_length - written;
    input[15] = counter++;
    if (TC_AES_dynamic_CMAC_init(&cmac, key) != TC_OK ||
        TC_AES_dynamic_CMAC_update(&cmac, (TC_bytes){input, input_length}) != TC_OK ||
        TC_AES_dynamic_CMAC_final(&cmac, (TC_buffer){tag, sizeof tag}) != TC_OK) {
      TC_AES_dynamic_CMAC_clear(&cmac);
      TC_secure_zero(input, sizeof input);
      TC_secure_zero(tag, sizeof tag);
      return TC_ERROR;
    }
    if (take > sizeof tag)
      take = sizeof tag;
    memcpy(output + written, tag, take);
    written += take;
  }
  TC_secure_zero(input, sizeof input);
  TC_secure_zero(tag, sizeof tag);
  return TC_OK;
}

TC_SCP_result TC_SCP03_pseudorandom_card_challenge(TC_bytes static_encryption, TC_SCP03_mode mode,
                                                   TC_bytes sequence_counter,
                                                   TC_bytes application_aid,
                                                   TC_buffer card_challenge)
{
  TC_SCP_result result;
  if (!scp03_key_valid(static_encryption) || !scp03_mode_valid(mode) ||
      sequence_counter.length != 3 || application_aid.length < 5 || application_aid.length > 16 ||
      !tc_internal_span_valid(sequence_counter.data, sequence_counter.length) ||
      !tc_internal_span_valid(application_aid.data, application_aid.length))
    return TC_SCP_ARGUMENT;
  if ((sequence_counter.data[0] | sequence_counter.data[1] | sequence_counter.data[2]) == 0)
    return TC_SCP_INVALID;
  result = tc_scp_output_check(card_challenge, (size_t)mode);
  if (result != TC_SCP_OK)
    return result;
  if (!tc_internal_ranges_disjoint(card_challenge.data, card_challenge.capacity,
                                   static_encryption.data, static_encryption.length) ||
      !tc_internal_ranges_disjoint(card_challenge.data, card_challenge.capacity,
                                   sequence_counter.data, sequence_counter.length) ||
      !tc_internal_ranges_disjoint(card_challenge.data, card_challenge.capacity,
                                   application_aid.data, application_aid.length))
    return TC_SCP_ARGUMENT;
  if (scp03_kdf(static_encryption, 0x02, (uint16_t)((unsigned)mode * 8u), sequence_counter,
                application_aid, card_challenge.data, (size_t)mode) != TC_OK)
    return TC_SCP_ERROR;
  return TC_SCP_OK;
}

static TC_SCP_result scp03_derive_keys(TC_bytes static_encryption, TC_bytes static_mac,
                                       TC_bytes host_challenge, TC_bytes card_challenge,
                                       TC_SCP03_session_keys* keys)
{
  const uint16_t key_bits = (uint16_t)(keys->key_length * 8u);
  if (scp03_kdf(static_encryption, 0x04, key_bits, host_challenge, card_challenge,
                keys->encryption.data, keys->key_length) != TC_OK ||
      scp03_kdf(static_mac, 0x06, key_bits, host_challenge, card_challenge, keys->command_mac.data,
                keys->key_length) != TC_OK ||
      scp03_kdf(static_mac, 0x07, key_bits, host_challenge, card_challenge, keys->response_mac.data,
                keys->key_length) != TC_OK) {
    TC_SCP03_session_keys_clear(keys);
    return TC_SCP_ERROR;
  }
  return TC_SCP_OK;
}

TC_SCP_result TC_SCP03_session_keys_derive(TC_bytes static_encryption, TC_bytes static_mac,
                                           TC_SCP03_mode mode, TC_bytes host_challenge,
                                           TC_bytes card_challenge, TC_SCP03_session_keys* keys)
{
  TC_bytes inputs[] = {static_encryption, static_mac, host_challenge, card_challenge};
  TC_buffer outputs[3];
  size_t input_index;
  size_t output_index;

  if (keys == NULL || !scp03_key_valid(static_encryption) || !scp03_key_valid(static_mac) ||
      static_encryption.length != static_mac.length || !scp03_mode_valid(mode) ||
      host_challenge.length != (size_t)mode || card_challenge.length != (size_t)mode ||
      !tc_internal_span_valid(host_challenge.data, host_challenge.length) ||
      !tc_internal_span_valid(card_challenge.data, card_challenge.length) ||
      keys->key_length != static_encryption.length)
    return TC_SCP_ARGUMENT;

  outputs[0] = keys->encryption;
  outputs[1] = keys->command_mac;
  outputs[2] = keys->response_mac;
  for (output_index = 0; output_index < 3; ++output_index) {
    if (outputs[output_index].capacity != keys->key_length ||
        !tc_internal_span_valid(outputs[output_index].data, outputs[output_index].capacity))
      return TC_SCP_ARGUMENT;
    for (input_index = 0; input_index < sizeof inputs / sizeof inputs[0]; ++input_index)
      if (!tc_internal_ranges_disjoint(outputs[output_index].data, outputs[output_index].capacity,
                                       inputs[input_index].data, inputs[input_index].length))
        return TC_SCP_ARGUMENT;
  }

  return scp03_derive_keys(static_encryption, static_mac, host_challenge, card_challenge, keys);
}

static TC_SCP_result scp03_cryptogram(TC_bytes session_mac, TC_SCP03_mode mode,
                                      TC_bytes host_challenge, TC_bytes card_challenge,
                                      TC_buffer output, uint8_t constant)
{
  uint8_t tag[16];
  TC_SCP_result result = tc_scp_output_check(output, (size_t)mode);
  if (!scp03_key_valid(session_mac) || !scp03_mode_valid(mode) ||
      host_challenge.length != (size_t)mode || card_challenge.length != (size_t)mode ||
      !tc_internal_span_valid(host_challenge.data, host_challenge.length) ||
      !tc_internal_span_valid(card_challenge.data, card_challenge.length))
    return TC_SCP_ARGUMENT;
  if (result != TC_SCP_OK)
    return result;
  if (!tc_internal_ranges_disjoint(output.data, output.capacity, session_mac.data,
                                   session_mac.length) ||
      !tc_internal_ranges_disjoint(output.data, output.capacity, host_challenge.data,
                                   host_challenge.length) ||
      !tc_internal_ranges_disjoint(output.data, output.capacity, card_challenge.data,
                                   card_challenge.length))
    return TC_SCP_ARGUMENT;
  if (scp03_kdf(session_mac, constant, (uint16_t)((unsigned)mode * 8u), host_challenge,
                card_challenge, tag, (size_t)mode) != TC_OK) {
    TC_secure_zero(tag, sizeof tag);
    return TC_SCP_ERROR;
  }
  memcpy(output.data, tag, (size_t)mode);
  TC_secure_zero(tag, sizeof tag);
  return TC_SCP_OK;
}

static TC_SCP_result scp03_cryptogram_verify(TC_bytes session_mac, TC_SCP03_mode mode,
                                             TC_bytes host_challenge, TC_bytes card_challenge,
                                             TC_bytes cryptogram, uint8_t constant)
{
  uint8_t expected[16];
  TC_status status;
  if (!scp03_key_valid(session_mac) || !scp03_mode_valid(mode) ||
      host_challenge.length != (size_t)mode || card_challenge.length != (size_t)mode ||
      cryptogram.length != (size_t)mode ||
      !tc_internal_span_valid(host_challenge.data, host_challenge.length) ||
      !tc_internal_span_valid(card_challenge.data, card_challenge.length) ||
      !tc_internal_span_valid(cryptogram.data, cryptogram.length))
    return TC_SCP_ARGUMENT;
  status = scp03_kdf(session_mac, constant, (uint16_t)((unsigned)mode * 8u), host_challenge,
                     card_challenge, expected, (size_t)mode);
  return tc_internal_verify_tag(status, expected, sizeof expected, cryptogram.data,
                                cryptogram.length);
}

#if TC_SCP03_ENABLE_CARD
TC_SCP_result TC_SCP03_card_cryptogram(TC_bytes key, TC_SCP03_mode mode, TC_bytes host,
                                       TC_bytes card, TC_buffer output)
{
  return scp03_cryptogram(key, mode, host, card, output, 0x00);
}

TC_SCP_result TC_SCP03_host_cryptogram_verify(TC_bytes key, TC_SCP03_mode mode, TC_bytes host,
                                              TC_bytes card, TC_bytes cryptogram)
{
  return scp03_cryptogram_verify(key, mode, host, card, cryptogram, 0x01);
}
#endif

#if TC_SCP03_ENABLE_HOST
TC_SCP_result TC_SCP03_host_cryptogram(TC_bytes key, TC_SCP03_mode mode, TC_bytes host,
                                       TC_bytes card, TC_buffer output)
{
  return scp03_cryptogram(key, mode, host, card, output, 0x01);
}

TC_SCP_result TC_SCP03_card_cryptogram_verify(TC_bytes key, TC_SCP03_mode mode, TC_bytes host,
                                              TC_bytes card, TC_bytes cryptogram)
{
  return scp03_cryptogram_verify(key, mode, host, card, cryptogram, 0x00);
}
#endif

void TC_SCP03_session_keys_clear(TC_SCP03_session_keys* keys)
{
  if (keys == NULL)
    return;
  if (tc_internal_span_valid(keys->encryption.data, keys->encryption.capacity))
    TC_secure_zero(keys->encryption.data, keys->encryption.capacity);
  if (tc_internal_span_valid(keys->command_mac.data, keys->command_mac.capacity))
    TC_secure_zero(keys->command_mac.data, keys->command_mac.capacity);
  if (tc_internal_span_valid(keys->response_mac.data, keys->response_mac.capacity))
    TC_secure_zero(keys->response_mac.data, keys->response_mac.capacity);
  TC_secure_zero(keys, sizeof *keys);
}

static TC_SCP_result scp03_begin(TC_buffer storage, TC_SCP_role role,
                                 const TC_SCP03_configuration* configuration,
                                 TC_SCP03_challenges challenges, TC_bytes peer, TC_buffer output,
                                 TC_bytes* card_cryptogram)
{
  if (configuration == NULL)
    return TC_SCP_ARGUMENT;
  TC_SCP_result result = TC_SCP03_implementation_check(configuration->implementation);
  if (result != TC_SCP_OK)
    return result;
  const TC_SCP03_mode mode = (configuration->implementation & 1u) ? TC_SCP03_S16 : TC_SCP03_S8;
  const size_t width = (size_t)mode;
  const size_t key_length = configuration->static_encryption.length;
  if ((key_length != 16u && key_length != 24u && key_length != 32u) || storage.data == NULL ||
      !tc_internal_span_valid(storage.data, storage.capacity) ||
      (uintptr_t)storage.data % TC_SCP03_session_alignment() != 0 ||
      configuration->static_mac.length != key_length || challenges.host.length != width ||
      challenges.card.length != width || (role == TC_SCP_ROLE_HOST && peer.length != width) ||
      (role == TC_SCP_ROLE_CARD && card_cryptogram == NULL))
    return TC_SCP_ARGUMENT;
  const size_t needed = TC_SCP03_session_size(key_length);
  if (needed == 0)
    return TC_SCP_UNSUPPORTED;
  if (storage.capacity < needed || (role == TC_SCP_ROLE_CARD && output.capacity < width))
    return TC_SCP_LIMIT;
  const TC_bytes writable[] = {
      {storage.data, storage.capacity},
      {output.data, output.capacity},
      {(const uint8_t*)card_cryptogram, card_cryptogram == NULL ? 0 : sizeof *card_cryptogram}};
  const TC_bytes inputs[] = {{(const uint8_t*)configuration, sizeof *configuration},
                             configuration->static_encryption,
                             configuration->static_mac,
                             challenges.host,
                             challenges.card,
                             peer};
  if (!tc_internal_writes_disjoint(writable, sizeof writable / sizeof writable[0], inputs,
                                   sizeof inputs / sizeof inputs[0]))
    return TC_SCP_ARGUMENT;

  TC_secure_zero(storage.data, storage.capacity);
  tc_scp_aes_session* session = (tc_scp_aes_session*)storage.data;
  session->magic = TC_SCP03_SESSION_MAGIC;
  session->total_size = needed;
  session->key_length = (uint8_t)key_length;
  session->role = (uint8_t)role;
  session->mode = (uint8_t)mode;
  session->implementation = configuration->implementation;
  session->state = TC_SCP_SESSION_INITIALIZED;

  TC_SCP03_session_keys keys;
  tc_scp_aes_session_keys(session, &keys);
  result = scp03_derive_keys(configuration->static_encryption, configuration->static_mac,
                             challenges.host, challenges.card, &keys);
  uint8_t card_tag[16];
  if (result == TC_SCP_OK) {
    const TC_bytes mac_key = {keys.command_mac.data, key_length};
    const uint16_t bits = (uint16_t)(width * 8u);
    if (scp03_kdf(mac_key, 0x00, bits, challenges.host, challenges.card, card_tag, width) != TC_OK)
      result = TC_SCP_ERROR;
    else if (role == TC_SCP_ROLE_HOST && TC_ct_equal((TC_bytes){card_tag, width}, peer) != TC_OK)
      result = TC_SCP_INVALID;
    /* Before activation, the chaining slot holds the host cryptogram.
     * Both roles replace it with the MAC chain from EXTERNAL AUTHENTICATE. */
    else if (scp03_kdf(mac_key, 0x01, bits, challenges.host, challenges.card,
                       session->chaining_value, width) != TC_OK)
      result = TC_SCP_ERROR;
  }

  if (result == TC_SCP_OK) {
    if (role == TC_SCP_ROLE_HOST) {
      session->state = TC_SCP_SESSION_PEER_AUTHENTICATED;
    } else {
      memcpy(output.data, card_tag, width);
      *card_cryptogram = (TC_bytes){output.data, width};
    }
  } else {
    tc_scp_aes_session_abort(TC_SCP03_SESSION_MAGIC, storage);
  }
  TC_secure_zero(card_tag, sizeof card_tag);
  return result;
}

#if TC_SCP03_ENABLE_HOST
TC_SCP_result TC_SCP03_host_begin(TC_buffer storage, const TC_SCP03_configuration* configuration,
                                  TC_SCP03_challenges challenges, TC_bytes card_cryptogram)
{
  return scp03_begin(storage, TC_SCP_ROLE_HOST, configuration, challenges, card_cryptogram,
                     (TC_buffer){NULL, 0}, NULL);
}
#endif

#if TC_SCP03_ENABLE_CARD
TC_SCP_result TC_SCP03_card_begin(TC_buffer storage, const TC_SCP03_configuration* configuration,
                                  TC_SCP03_challenges challenges, TC_buffer output,
                                  TC_bytes* card_cryptogram)
{
  return scp03_begin(storage, TC_SCP_ROLE_CARD, configuration, challenges, (TC_bytes){NULL, 0},
                     output, card_cryptogram);
}
#endif

static int scp03_security_level_valid(uint8_t level)
{
  return level == 0x00 || level == 0x01 || level == 0x03 || level == 0x11 || level == 0x13 ||
         level == 0x33;
}

static void scp03_activate(tc_scp_aes_session* session, uint8_t security_level)
{
  session->security_level = security_level;
  session->base_security_level = security_level;
  session->state = TC_SCP_SESSION_ACTIVE;
  session->command_counter = 0;
  session->pending_response = 0;
}

static int scp03_external_cla(uint8_t cla)
{
  return (cla & 0xfcu) == 0x84u || (cla & 0xf0u) == 0xe0u;
}

static int scp03_external_level(const tc_scp_aes_session* session, uint8_t level)
{
  return scp03_security_level_valid(level) &&
         (!(level & TC_SCP_SECURITY_R_MAC) || (session->implementation & 0x20u)) &&
         (!(level & TC_SCP_SECURITY_R_ENCRYPTION) || (session->implementation & 0x40u));
}

static TC_SCP_result scp03_external_mac(tc_scp_aes_session* session, TC_SCP_command command,
                                        uint8_t* mac, uint8_t chaining[16])
{
  TC_SCP03_session_keys keys;
  const uint8_t initial[16] = {0};
  tc_scp_aes_session_keys(session, &keys);
  return tc_scp_aes_command_mac((TC_bytes){keys.command_mac.data, keys.key_length},
                                (TC_SCP03_mode)session->mode, (TC_bytes){initial, sizeof initial},
                                command, (TC_buffer){mac, session->mode},
                                (TC_buffer){chaining, 16});
}

#if TC_SCP03_ENABLE_HOST
TC_SCP_result TC_SCP03_host_external_command(TC_buffer storage, uint8_t cla, uint8_t security_level,
                                             TC_buffer output, TC_SCP_command* command)
{
  tc_scp_aes_session* session = tc_scp_aes_session_get(storage, TC_SCP03_SESSION_MAGIC);
  uint8_t data[32], chaining[16];
  TC_SCP_result result;
  if (session == NULL || command == NULL || !scp03_external_cla(cla) ||
      !tc_internal_span_valid(output.data, output.capacity))
    return TC_SCP_ARGUMENT;
  if (session->role != TC_SCP_ROLE_HOST || session->state != TC_SCP_SESSION_PEER_AUTHENTICATED ||
      session->pending_response || !scp03_external_level(session, security_level))
    return TC_SCP_INVALID;
  const size_t width = session->mode;
  if (output.capacity < 2 * width)
    return TC_SCP_LIMIT;
  const TC_bytes writable[] = {{storage.data, session->total_size},
                               {output.data, output.capacity},
                               {(const uint8_t*)command, sizeof *command}};
  if (!tc_internal_writes_disjoint(writable, 3, NULL, 0))
    return TC_SCP_ARGUMENT;

  TC_SCP_command auth = {cla, 0x82, security_level, 0, {data, width}};
  memcpy(data, session->chaining_value, width);
  result = scp03_external_mac(session, auth, data + width, chaining);
  if (result == TC_SCP_OK) {
    memcpy(output.data, data, 2 * width);
    auth.data = (TC_bytes){output.data, 2 * width};
    *command = auth;
    memcpy(session->chaining_value, chaining, sizeof chaining);
    session->base_security_level = security_level;
    session->pending_response = 1;
  }
  TC_secure_zero(data, sizeof data);
  TC_secure_zero(chaining, sizeof chaining);
  return result;
}

TC_SCP_result TC_SCP03_host_external_finish(TC_buffer storage, uint16_t status_word)
{
  tc_scp_aes_session* session = tc_scp_aes_session_get(storage, TC_SCP03_SESSION_MAGIC);
  if (session == NULL)
    return TC_SCP_ARGUMENT;
  const tc_scp_external_action action = tc_scp_external_result(
      session->role,
      session->state == TC_SCP_SESSION_PEER_AUTHENTICATED && session->pending_response,
      status_word);
  if (action == TC_SCP_EXTERNAL_UNEXPECTED)
    return TC_SCP_INVALID;
  if (action == TC_SCP_EXTERNAL_ABORT) {
    tc_scp_aes_session_abort(TC_SCP03_SESSION_MAGIC, storage);
    return TC_SCP_INVALID;
  }
  scp03_activate(session, session->base_security_level);
  return TC_SCP_OK;
}
#endif

#if TC_SCP03_ENABLE_CARD
TC_SCP_result TC_SCP03_card_external_accept(TC_buffer storage, TC_SCP_command command)
{
  tc_scp_aes_session* session = tc_scp_aes_session_get(storage, TC_SCP03_SESSION_MAGIC);
  uint8_t expected[16], chaining[16];
  if (session == NULL || !tc_internal_span_valid(command.data.data, command.data.length))
    return TC_SCP_ARGUMENT;
  if (session->role != TC_SCP_ROLE_CARD || session->state != TC_SCP_SESSION_INITIALIZED)
    return TC_SCP_INVALID;
  const size_t width = session->mode;
  const TC_bytes writable = {storage.data, session->total_size};
  if (!tc_internal_writes_disjoint(&writable, 1, &command.data, 1))
    return TC_SCP_ARGUMENT;
  if (!scp03_external_cla(command.cla) || command.ins != 0x82 || command.p2 != 0 ||
      !scp03_external_level(session, command.p1) || command.data.length != 2 * width) {
    tc_scp_aes_session_abort(TC_SCP03_SESSION_MAGIC, storage);
    return TC_SCP_INVALID;
  }
  const TC_bytes received = {command.data.data + width, width};
  command.data.length = width;
  TC_SCP_result result = scp03_external_mac(session, command, expected, chaining);
  if (result == TC_SCP_OK && TC_ct_equal((TC_bytes){expected, width}, received) != TC_OK)
    result = TC_SCP_INVALID;
  if (result == TC_SCP_OK &&
      TC_ct_equal((TC_bytes){session->chaining_value, width}, command.data) != TC_OK)
    result = TC_SCP_INVALID;
  if (result == TC_SCP_OK) {
    memcpy(session->chaining_value, chaining, sizeof chaining);
    scp03_activate(session, command.p1);
  } else {
    tc_scp_aes_session_abort(TC_SCP03_SESSION_MAGIC, storage);
  }
  TC_secure_zero(expected, sizeof expected);
  TC_secure_zero(chaining, sizeof chaining);
  return result;
}
#endif

TC_SCP_result TC_SCP03_session_begin_rmac(TC_buffer storage, uint8_t response_security_level)
{
  tc_scp_aes_session* session = tc_scp_aes_session_get(storage, TC_SCP03_SESSION_MAGIC);
  uint8_t support;
  if (!tc_scp_aes_session_active(session, (TC_SCP_role)(session != NULL ? session->role : 0)) ||
      session->pending_response)
    return session == NULL ? TC_SCP_ARGUMENT : TC_SCP_INVALID;
  if (response_security_level != TC_SCP_SECURITY_R_MAC &&
      response_security_level != (TC_SCP_SECURITY_R_MAC | TC_SCP_SECURITY_R_ENCRYPTION))
    return TC_SCP_ARGUMENT;
  if (!(session->security_level & TC_SCP_SECURITY_C_MAC))
    return TC_SCP_INVALID;
  support = (uint8_t)(session->implementation & 0x60u);
  if (response_security_level == TC_SCP_SECURITY_R_MAC) {
    if ((session->security_level & TC_SCP_SECURITY_R_MAC) || support == 0)
      return support == 0 ? TC_SCP_UNSUPPORTED : TC_SCP_INVALID;
  } else {
    if ((session->security_level & TC_SCP_SECURITY_R_ENCRYPTION) ||
        !(session->security_level & TC_SCP_SECURITY_C_ENCRYPTION))
      return TC_SCP_INVALID;
    if (support != 0x60u)
      return TC_SCP_UNSUPPORTED;
  }
  session->security_level = (uint8_t)(session->security_level | response_security_level);
  return TC_SCP_OK;
}

TC_SCP_result TC_SCP03_session_end_rmac(TC_buffer storage)
{
  tc_scp_aes_session* session = tc_scp_aes_session_get(storage, TC_SCP03_SESSION_MAGIC);
  if (!tc_scp_aes_session_active(session, (TC_SCP_role)(session != NULL ? session->role : 0)) ||
      session->pending_response)
    return session == NULL ? TC_SCP_ARGUMENT : TC_SCP_INVALID;
  if ((session->security_level & (TC_SCP_SECURITY_R_MAC | TC_SCP_SECURITY_R_ENCRYPTION)) ==
      (session->base_security_level & (TC_SCP_SECURITY_R_MAC | TC_SCP_SECURITY_R_ENCRYPTION)))
    return TC_SCP_INVALID;
  session->security_level = session->base_security_level;
  return TC_SCP_OK;
}

#endif
