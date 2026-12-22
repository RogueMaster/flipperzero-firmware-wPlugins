/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include <string.h>
#include "internal.h"
#include "iso9797_internal.h"
#include "mac_core_internal.h"
#include "scp_tdea_internal.h"

#if TC_SCP_TDEA_CORE
int tc_scp_span_is(TC_bytes span, size_t length)
{
  return span.length == length && tc_internal_span_valid(span.data, span.length);
}

int tc_scp_disjoint(const void* output, size_t length, TC_bytes input)
{
  return tc_internal_ranges_disjoint(output, length, input.data, input.length);
}

int tc_scp_tdea_storage_disjoint(const void* session, size_t session_size,
                                 const TC_SCP_TDEA_workspace* workspace, const TC_bytes* buffers,
                                 size_t buffer_count)
{
  if (workspace == NULL ||
      !tc_scp_disjoint(session, session_size,
                       (TC_bytes){(const uint8_t*)workspace, sizeof *workspace}))
    return 0;
  for (size_t i = 0; i < buffer_count; ++i) {
    if (!tc_internal_span_valid(buffers[i].data, buffers[i].length) ||
        !tc_scp_disjoint(session, session_size, buffers[i]) ||
        !tc_scp_disjoint(workspace, sizeof *workspace, buffers[i]))
      return 0;
  }
  return 1;
}

int tc_scp_tdea_io_disjoint(const void* session, size_t session_size,
                            const TC_SCP_TDEA_workspace* workspace, const TC_bytes* writes,
                            size_t write_count, const TC_bytes* inputs, size_t input_count)
{
  return tc_scp_tdea_storage_disjoint(session, session_size, workspace, writes, write_count) &&
         tc_scp_tdea_storage_disjoint(session, session_size, workspace, inputs, input_count) &&
         tc_internal_writes_disjoint(writes, write_count, inputs, input_count);
}

TC_status tc_scp_key_load(TC_SCP_TDEA_workspace* workspace, TC_bytes key)
{
  if (workspace == NULL || !tc_scp_span_is(key, 16))
    return TC_ERROR;
#if TC_DES_REJECT_WEAK_KEYS
  if (tc_des_bundle_is_rejected(key.data, key.length))
    return TC_ERROR;
#endif
  tc_des_schedule_key(workspace->key.schedule, key.data, key.length);
  return TC_OK;
}

void tc_scp_tdea_encrypt(TC_SCP_TDEA_workspace* workspace, uint8_t block[8])
{
  tc_des_encrypt_scheduled(workspace->key.schedule, block, 1);
}

#if TC_SCP01_ENABLE_HOST || TC_SCP_ENABLE_02
TC_status tc_scp_tdea_cbc_encrypt(TC_SCP_TDEA_workspace* workspace, uint8_t* data, size_t length)
{
  const tc_des_block_key key = {workspace->key.schedule, 1};
  const tc_block_cipher cipher = tc_des_block_cipher(&key);
  uint8_t iv[8] = {0};
  const TC_status status = tc_block_cbc_encrypt(&cipher, iv, data, length);
  TC_secure_zero(iv, sizeof iv);
  return status;
}

#endif

#if TC_SCP01_ENABLE_CARD || TC_SCP02_ENABLE_CARD
TC_status tc_scp_tdea_cbc_decrypt(TC_SCP_TDEA_workspace* workspace, uint8_t* data, size_t length)
{
  const tc_des_block_key key = {workspace->key.schedule, 1};
  const tc_block_cipher cipher = tc_des_block_cipher_inverse(&key);
  uint8_t iv[8] = {0};
  const TC_status status = tc_block_cbc_decrypt(&cipher, iv, data, length);
  TC_secure_zero(iv, sizeof iv);
  return status;
}
#endif

static TC_status mac_blocks(const tc_block_cipher* cipher, uint8_t chain[8], TC_bytes data)
{
  for (size_t i = 0; i < data.length; i += 8)
    if (tc_mac_cbc_block(cipher, chain, data.data + i) != TC_OK)
      return TC_ERROR;
  return TC_OK;
}

static TC_status tdea_mac(TC_SCP_TDEA_workspace* workspace, TC_bytes data, const uint8_t iv[8],
                          int retail, uint8_t tag[8])
{
  if (!data.length || data.length % 8)
    return TC_ERROR;
  const TC_DES_key_bundle* bundle = &workspace->key;
  const TC_DES_round_key* schedule = bundle->schedule;
  const tc_des_block_key key = {schedule, !retail};
  const tc_block_cipher cipher = tc_des_block_cipher(&key);
  uint8_t chain[8];
  memcpy(chain, iv, sizeof chain);
  const TC_status status = mac_blocks(&cipher, chain, data);
  if (status == TC_OK) {
    if (retail)
      tc_des_retail_mac_finish(schedule, schedule, chain);
    memcpy(tag, chain, sizeof chain);
  }
  TC_secure_zero(chain, sizeof chain);
  return status;
}

TC_status tc_scp_full_mac(TC_SCP_TDEA_workspace* workspace, TC_bytes data, const uint8_t iv[8],
                          uint8_t tag[8])
{
  return tdea_mac(workspace, data, iv, 0, tag);
}

TC_status tc_scp_retail_mac(TC_SCP_TDEA_workspace* workspace, TC_bytes data, const uint8_t iv[8],
                            uint8_t tag[8])
{
  return tdea_mac(workspace, data, iv, 1, tag);
}

TC_status tc_scp_pad80(TC_bytes input, TC_buffer output, size_t prefix, size_t* written)
{
  size_t used;
  if (written == NULL || !tc_internal_span_valid(input.data, input.length) ||
      !tc_internal_span_valid(output.data, output.capacity) || prefix > SIZE_MAX - 8u ||
      input.length > SIZE_MAX - 8u - prefix)
    return TC_ERROR;
  used = (prefix + input.length + 8u) & ~(size_t)7u;
  if (used > output.capacity)
    return TC_ERROR;
  if (input.length != 0)
    memmove(output.data + prefix, input.data, input.length);
  tc_internal_iso9797_pad80_write(output.data + prefix + input.length,
                                  used - prefix - input.length);
  *written = used;
  return TC_OK;
}

/* The receive paths validate block alignment and length before these scans.
 * Return a candidate in the last block even when the encoding is invalid. */
#if TC_SCP01_ENABLE_CARD
int tc_scp01_clear_length(const uint8_t* data, size_t length, size_t* clear_length)
{
  const size_t candidate = data[0];
  const unsigned range = (candidate >= length - 8u) & (candidate < length) & (candidate != 0);
  const size_t valid_mask = (size_t)0 - range;
  const size_t plain = (candidate & valid_mask) | ((length - 8u) & ~valid_mask);
  unsigned difference = 0;
  for (size_t i = length - 8u; i < length; ++i) {
    const unsigned after_data = 0u - (unsigned)(i > plain);
    const unsigned marker = 0u - (unsigned)(i == plain + 1u);
    difference |= after_data & (data[i] ^ (marker & 0x80u));
  }
  *clear_length = plain;
  return (int)(range & (difference == 0));
}

#endif

/* Decryption stages payload at scratch + 5. The unpadded length is within
 * its last block, so the MAC transcript needs either wire_length bytes or
 * one more block. Compute both candidates before selecting the result. */
static TC_status command_mac_encrypted(TC_SCP_TDEA_workspace* workspace, size_t plain_length,
                                       size_t wire_length, int retail, uint8_t iv[8],
                                       uint8_t tag[8])
{
  uint8_t* message = workspace->scratch;
  uint8_t shorter[8];
  const size_t total = wire_length + 8u;
  const unsigned use_longer = 0u - (unsigned)(5u + plain_length >= wire_length);
  memset(message + 5u + wire_length, 0, 3);
  for (size_t i = 5; i < total; ++i) {
    const unsigned keep = 0u - (unsigned)(i < 5u + plain_length);
    const unsigned mark = 0u - (unsigned)(i == 5u + plain_length);
    message[i] = (uint8_t)((message[i] & keep) | (0x80u & mark));
  }
  const TC_DES_key_bundle* bundle = &workspace->key;
  const TC_DES_round_key* schedule = bundle->schedule;
  const tc_des_block_key key = {schedule, !retail};
  const tc_block_cipher cipher = tc_des_block_cipher(&key);
  if (mac_blocks(&cipher, iv, (TC_bytes){message, wire_length}) != TC_OK)
    return TC_ERROR;
  memcpy(shorter, iv, sizeof shorter);
  const TC_status status = tc_mac_cbc_block(&cipher, iv, message + wire_length);
  if (status == TC_OK) {
    if (retail) {
      tc_des_retail_mac_finish(schedule, schedule, shorter);
      tc_des_retail_mac_finish(schedule, schedule, iv);
    }
    for (size_t i = 0; i < sizeof shorter; ++i)
      tag[i] = (uint8_t)((iv[i] & use_longer) | (shorter[i] & ~use_longer));
  }
  TC_secure_zero(shorter, sizeof shorter);
  return status;
}

TC_SCP_result tc_scp_command_mac(TC_SCP_TDEA_workspace* workspace, TC_bytes key,
                                 const uint8_t chain[8], TC_SCP_command command, int retail,
                                 int encrypt_icv, int unmodified, size_t wire_length,
                                 uint8_t tag[8])
{
  uint8_t* message = workspace->scratch;
  uint8_t iv[8];
  size_t padded = 0;
  if (command.data.length > UINT8_MAX - 8u)
    return TC_SCP_LIMIT;
  if (!wire_length && tc_scp_pad80(command.data, (TC_buffer){message, sizeof workspace->scratch}, 5,
                                   &padded) != TC_OK)
    return TC_SCP_LIMIT;
  if (tc_scp_key_load(workspace, key) != TC_OK)
    return TC_SCP_ERROR;
  message[0] = tc_scp_mac_cla(command.cla, !unmodified);
  message[1] = command.ins;
  message[2] = command.p1;
  message[3] = command.p2;
  message[4] = (uint8_t)(command.data.length + (unmodified ? 0u : 8u));
  memcpy(iv, chain, sizeof iv);
  if (encrypt_icv) {
    if (retail) {
      const TC_DES_key_bundle* bundle = &workspace->key;
      tc_des_cipher_block(bundle->schedule, iv, 0);
    } else {
      tc_scp_tdea_encrypt(workspace, iv);
    }
  }
  TC_status status = TC_OK;
  if (wire_length)
    status = command_mac_encrypted(workspace, command.data.length, wire_length, retail, iv, tag);
  else if (retail)
    status = tc_scp_retail_mac(workspace, (TC_bytes){message, padded}, iv, tag);
  else
    status = tc_scp_full_mac(workspace, (TC_bytes){message, padded}, iv, tag);
  TC_secure_zero(iv, sizeof iv);
  return status == TC_OK ? TC_SCP_OK : TC_SCP_ERROR;
}

int tc_scp_external_cla(uint8_t cla, int supplementary)
{
  return (cla & 0xfcu) == 0x84u || (supplementary && (cla & 0xf0u) == 0xe0u);
}

static TC_SCP_result external_mac(TC_SCP_TDEA_workspace* workspace, TC_bytes key,
                                  TC_SCP_command command, unsigned mac_options, uint8_t tag[8])
{
  const uint8_t initial_icv[8] = {0};
  /* The selected security level takes effect after this command. The command
   * itself uses a C-MAC with the initial ICV and carries the clear cryptogram. */
  const TC_SCP_result result = tc_scp_command_mac(
      workspace, key, initial_icv, command, (mac_options & TC_SCP_EXTERNAL_RETAIL) != 0, 0,
      (mac_options & TC_SCP_EXTERNAL_UNMODIFIED) != 0, 0, tag);
  TC_secure_zero(workspace, sizeof *workspace);
  return result;
}

#if TC_SCP01_ENABLE_HOST || TC_SCP02_ENABLE_HOST
TC_SCP_result tc_scp_tdea_verify_peer(const void* session, size_t session_size,
                                      const TC_SCP_TDEA_workspace* workspace,
                                      const uint8_t expected[TC_SCP_TDEA_CRYPTOGRAM_BYTES],
                                      TC_bytes received, uint8_t* state)
{
  if (!tc_scp_tdea_storage_disjoint(session, session_size, workspace, &received, 1))
    return TC_SCP_ARGUMENT;
  const TC_SCP_result result = tc_scp_compare(expected, received);
  if (result == TC_SCP_OK)
    *state = TC_SCP_SESSION_PEER_AUTHENTICATED;
  return result;
}

TC_SCP_result tc_scp_external_build(TC_SCP_TDEA_workspace* workspace, TC_bytes key,
                                    TC_SCP_command auth, unsigned mac_options, TC_buffer output,
                                    uint8_t tag[8], TC_SCP_command* command)
{
  const TC_SCP_result result = external_mac(workspace, key, auth, mac_options, tag);
  if (result != TC_SCP_OK)
    return result;
  memcpy(output.data, auth.data.data, 8);
  memcpy(output.data + 8, tag, 8);
  auth.data = (TC_bytes){output.data, 16};
  *command = auth;
  return TC_SCP_OK;
}
#endif

#if TC_SCP01_ENABLE_CARD || TC_SCP02_ENABLE_CARD
TC_SCP_result tc_scp_external_check(TC_SCP_TDEA_workspace* workspace, TC_bytes key,
                                    TC_SCP_command command, unsigned mac_options,
                                    const uint8_t host_cryptogram[8], uint8_t tag[8])
{
  if (command.ins != 0x82 || command.p2 != 0 || command.data.length != 16)
    return TC_SCP_INVALID;
  const TC_bytes received_tag = {command.data.data + 8, 8};
  command.data.length = 8;
  const TC_SCP_result result = external_mac(workspace, key, command, mac_options, tag);
  if (result != TC_SCP_OK)
    return result;
  const unsigned mac_valid = (unsigned)(tc_scp_compare(tag, received_tag) == TC_SCP_OK);
  const unsigned cryptogram_valid =
      (unsigned)(tc_scp_compare(host_cryptogram, command.data) == TC_SCP_OK);
  return (mac_valid & cryptogram_valid) != 0 ? TC_SCP_OK : TC_SCP_INVALID;
}
#endif

#if !(TC_SCP01_ENABLE_CARD || TC_SCP02_ENABLE_CARD)
static
#endif
    uint8_t tc_scp_clear_cla(uint8_t cla)
{
  return (uint8_t)(cla & ((cla & 0x40u) ? ~0x20u : ~0x0cu));
}

uint8_t tc_scp_wire_cla(uint8_t cla)
{
  return (uint8_t)(tc_scp_clear_cla(cla) | ((cla & 0x40u) ? 0x20u : 0x04u));
}

uint8_t tc_scp_mac_cla(uint8_t cla, int protected_header)
{
  /* A C-MAC/R-MAC with logical channel zero always uses first CLA coding. */
  const uint8_t base = (uint8_t)(tc_scp_clear_cla(cla) & ((cla & 0x40u) ? 0x90u : 0xf0u));
  return (uint8_t)(base | (protected_header ? 0x04u : 0));
}

int tc_scp_level_valid(uint8_t level, int rmac)
{
  uint8_t allowed = (uint8_t)(0x03u | (rmac ? 0x10u : 0));
  return !(level & (uint8_t)~allowed) && (!(level & 2u) || (level & 1u));
}

TC_SCP_result tc_scp_compare(const uint8_t expected[8], TC_bytes received)
{
  if (!tc_scp_span_is(received, 8))
    return TC_SCP_ARGUMENT;
  return TC_ct_equal((TC_bytes){expected, 8}, received) == TC_OK ? TC_SCP_OK : TC_SCP_INVALID;
}
#endif
