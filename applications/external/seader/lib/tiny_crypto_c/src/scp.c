/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */

#include <string.h>
#include <tiny_crypto/scp.h>
#include "scp_tdea_internal.h"
#include "internal.h"

#if TC_SCP_TDEA_CORE
static TC_status cryptogram_mac(TC_SCP_TDEA_workspace* workspace, TC_bytes key,
                                const uint8_t data[16], uint8_t tag[8])
{
  const uint8_t iv[TC_DES_BLOCKLEN] = {0};
  size_t length = 0;
  TC_status status = tc_scp_key_load(workspace, key);
  if (status == TC_OK)
    status = tc_scp_pad80((TC_bytes){data, 16},
                          (TC_buffer){workspace->scratch, sizeof workspace->scratch}, 0, &length);
  if (status == TC_OK)
    status = tc_scp_full_mac(workspace, (TC_bytes){workspace->scratch, length}, iv, tag);
  TC_secure_zero(workspace, sizeof *workspace);
  return status;
}

static TC_SCP_result cryptogram_write(TC_SCP_TDEA_workspace* workspace, TC_bytes key,
                                      const uint8_t data[16], TC_buffer output,
                                      const TC_bytes* inputs, size_t input_count)
{
  uint8_t tag[TC_SCP_TDEA_CRYPTOGRAM_BYTES];
  if (!tc_scp_span_is(key, TC_SCP_TDEA_KEY_BYTES))
    return TC_SCP_ARGUMENT;
  const TC_SCP_result checked = tc_scp_output_check(output, sizeof tag);
  if (checked != TC_SCP_OK)
    return checked;
  if (!tc_scp_tdea_storage_disjoint(output.data, sizeof tag, workspace, inputs, input_count))
    return TC_SCP_ARGUMENT;
  if (cryptogram_mac(workspace, key, data, tag) != TC_OK) {
    TC_secure_zero(tag, sizeof tag);
    return TC_SCP_ERROR;
  }
  memcpy(output.data, tag, sizeof tag);
  TC_secure_zero(tag, sizeof tag);
  return TC_SCP_OK;
}

static TC_SCP_result cryptogram_verify(TC_SCP_TDEA_workspace* workspace, TC_bytes key,
                                       const uint8_t data[16], TC_bytes received,
                                       const TC_bytes* inputs, size_t input_count)
{
  uint8_t expected[TC_SCP_TDEA_CRYPTOGRAM_BYTES];
  TC_status status;
  if (!tc_scp_span_is(key, TC_SCP_TDEA_KEY_BYTES) ||
      !tc_scp_span_is(received, TC_SCP_TDEA_CRYPTOGRAM_BYTES) ||
      !tc_scp_tdea_storage_disjoint(NULL, 0, workspace, inputs, input_count))
    return TC_SCP_ARGUMENT;
  status = cryptogram_mac(workspace, key, data, expected);
  return tc_internal_verify_tag(status, expected, sizeof expected, received.data, received.length);
}
#endif

#if TC_SCP_ENABLE_02
static TC_status scp02_derive_one(TC_SCP_TDEA_workspace* workspace, TC_bytes static_key,
                                  const uint8_t constant[2], TC_bytes sequence_counter,
                                  uint8_t output[16])
{
  TC_status status = tc_scp_key_load(workspace, static_key);
  if (status != TC_OK)
    return status;
  output[0] = constant[0];
  output[1] = constant[1];
  memcpy(output + 2, sequence_counter.data, 2);
  memset(output + 4, 0, 12);
  return tc_scp_tdea_cbc_encrypt(workspace, output, 16);
}

TC_SCP_result
tc_scp02_session_keys_derive_for_counters(TC_SCP_TDEA_workspace* workspace,
                                          TC_bytes static_encryption, TC_bytes static_mac,
                                          TC_bytes static_data_encryption, TC_bytes command_counter,
                                          TC_bytes response_counter, TC_SCP02_session_keys* out)
{
  static const uint8_t c_mac[2] = {0x01, 0x01};
  static const uint8_t r_mac[2] = {0x01, 0x02};
  static const uint8_t enc[2] = {0x01, 0x82};
  static const uint8_t dek[2] = {0x01, 0x81};
  TC_SCP02_session_keys keys;
  TC_bytes inputs[] = {static_encryption, static_mac, static_data_encryption, command_counter,
                       response_counter};
  if (out == NULL || !tc_scp_span_is(static_encryption, 16) || !tc_scp_span_is(static_mac, 16) ||
      !tc_scp_span_is(static_data_encryption, 16) || !tc_scp_span_is(command_counter, 2) ||
      !tc_scp_span_is(response_counter, 2))
    return TC_SCP_ARGUMENT;
  if (!tc_scp_tdea_storage_disjoint(out, sizeof *out, workspace, inputs,
                                    sizeof inputs / sizeof inputs[0]))
    return TC_SCP_ARGUMENT;
  if (scp02_derive_one(workspace, static_encryption, enc, command_counter, keys.encryption) !=
          TC_OK ||
      scp02_derive_one(workspace, static_mac, c_mac, command_counter, keys.command_mac) != TC_OK ||
      scp02_derive_one(workspace, static_mac, r_mac, response_counter, keys.response_mac) !=
          TC_OK ||
      scp02_derive_one(workspace, static_data_encryption, dek, response_counter,
                       keys.data_encryption) != TC_OK) {
    TC_secure_zero(workspace, sizeof *workspace);
    TC_secure_zero(&keys, sizeof keys);
    return TC_SCP_ERROR;
  }
  memcpy(out, &keys, sizeof keys);
  TC_secure_zero(workspace, sizeof *workspace);
  TC_secure_zero(&keys, sizeof keys);
  return TC_SCP_OK;
}

TC_SCP_result TC_SCP02_session_keys_derive(TC_SCP_TDEA_workspace* workspace,
                                           TC_bytes static_encryption, TC_bytes static_mac,
                                           TC_bytes static_data_encryption,
                                           TC_bytes sequence_counter, TC_SCP02_session_keys* out)
{
  return tc_scp02_session_keys_derive_for_counters(workspace, static_encryption, static_mac,
                                                   static_data_encryption, sequence_counter,
                                                   sequence_counter, out);
}

static int scp02_cryptogram_data(TC_bytes host, TC_bytes sequence, TC_bytes card,
                                 int host_cryptogram, uint8_t data[16])
{
  if (!tc_scp_span_is(host, 8) || !tc_scp_span_is(sequence, 2) || !tc_scp_span_is(card, 6))
    return 0;
  if (host_cryptogram) {
    memcpy(data, sequence.data, 2);
    memcpy(data + 2, card.data, 6);
    memcpy(data + 8, host.data, 8);
  } else {
    memcpy(data, host.data, 8);
    memcpy(data + 8, sequence.data, 2);
    memcpy(data + 10, card.data, 6);
  }
  return 1;
}

TC_SCP_result tc_scp02_cryptogram(TC_SCP_TDEA_workspace* workspace, TC_bytes key, TC_bytes host,
                                  TC_bytes sequence, TC_bytes card, TC_buffer output,
                                  int host_cryptogram)
{
  uint8_t data[16];
  TC_bytes inputs[] = {key, host, sequence, card};
  TC_SCP_result result;
  if (!scp02_cryptogram_data(host, sequence, card, host_cryptogram, data))
    return TC_SCP_ARGUMENT;
  result = cryptogram_write(workspace, key, data, output, inputs, sizeof inputs / sizeof inputs[0]);
  TC_secure_zero(data, sizeof data);
  return result;
}

static TC_SCP_result tc_scp02_verify(TC_SCP_TDEA_workspace* workspace, TC_bytes key, TC_bytes host,
                                     TC_bytes sequence, TC_bytes card, TC_bytes cryptogram,
                                     int host_cryptogram)
{
  uint8_t data[16];
  const TC_bytes inputs[] = {key, host, sequence, card, cryptogram};
  TC_SCP_result result;
  if (!scp02_cryptogram_data(host, sequence, card, host_cryptogram, data))
    return TC_SCP_ARGUMENT;
  result =
      cryptogram_verify(workspace, key, data, cryptogram, inputs, sizeof inputs / sizeof inputs[0]);
  TC_secure_zero(data, sizeof data);
  return result;
}

#if TC_SCP02_ENABLE_CARD
TC_SCP_result TC_SCP02_card_cryptogram(TC_SCP_TDEA_workspace* workspace, TC_bytes key,
                                       TC_bytes host, TC_bytes sequence, TC_bytes card,
                                       TC_buffer output)
{
  return tc_scp02_cryptogram(workspace, key, host, sequence, card, output, 0);
}
#endif
#if TC_SCP02_ENABLE_HOST
TC_SCP_result TC_SCP02_host_cryptogram(TC_SCP_TDEA_workspace* workspace, TC_bytes key,
                                       TC_bytes host, TC_bytes sequence, TC_bytes card,
                                       TC_buffer output)
{
  return tc_scp02_cryptogram(workspace, key, host, sequence, card, output, 1);
}
TC_SCP_result TC_SCP02_card_cryptogram_verify(TC_SCP_TDEA_workspace* workspace, TC_bytes key,
                                              TC_bytes host, TC_bytes sequence, TC_bytes card,
                                              TC_bytes cryptogram)
{
  return tc_scp02_verify(workspace, key, host, sequence, card, cryptogram, 0);
}
#endif
#if TC_SCP02_ENABLE_CARD
TC_SCP_result TC_SCP02_host_cryptogram_verify(TC_SCP_TDEA_workspace* workspace, TC_bytes key,
                                              TC_bytes host, TC_bytes sequence, TC_bytes card,
                                              TC_bytes cryptogram)
{
  return tc_scp02_verify(workspace, key, host, sequence, card, cryptogram, 1);
}
#endif
void TC_SCP02_session_keys_clear(TC_SCP02_session_keys* keys)
{
  if (keys != NULL)
    TC_secure_zero(keys, sizeof *keys);
}
#endif

#if TC_SCP_ENABLE_01
static TC_status scp01_derive_one(TC_SCP_TDEA_workspace* workspace, TC_bytes static_key,
                                  const uint8_t derivation[16], uint8_t output[16])
{
  TC_status status = tc_scp_key_load(workspace, static_key);
  if (status != TC_OK)
    return status;
  memcpy(output, derivation, 16);
  tc_scp_tdea_encrypt(workspace, output);
  tc_scp_tdea_encrypt(workspace, output + TC_DES_BLOCKLEN);
  return TC_OK;
}

TC_SCP_result TC_SCP01_session_keys_derive(TC_SCP_TDEA_workspace* workspace,
                                           TC_bytes static_encryption, TC_bytes static_mac,
                                           TC_bytes host_challenge, TC_bytes card_challenge,
                                           TC_SCP01_session_keys* out)
{
  TC_SCP01_session_keys keys;
  uint8_t derivation[16];
  TC_bytes inputs[] = {static_encryption, static_mac, host_challenge, card_challenge};
  if (out == NULL || !tc_scp_span_is(static_encryption, 16) || !tc_scp_span_is(static_mac, 16) ||
      !tc_scp_span_is(host_challenge, 8) || !tc_scp_span_is(card_challenge, 8))
    return TC_SCP_ARGUMENT;
  if (!tc_scp_tdea_storage_disjoint(out, sizeof *out, workspace, inputs,
                                    sizeof inputs / sizeof inputs[0]))
    return TC_SCP_ARGUMENT;
  memcpy(derivation, card_challenge.data + 4, 4);
  memcpy(derivation + 4, host_challenge.data, 4);
  memcpy(derivation + 8, card_challenge.data, 4);
  memcpy(derivation + 12, host_challenge.data + 4, 4);
  if (scp01_derive_one(workspace, static_encryption, derivation, keys.encryption) != TC_OK ||
      scp01_derive_one(workspace, static_mac, derivation, keys.command_mac) != TC_OK) {
    TC_secure_zero(workspace, sizeof *workspace);
    TC_secure_zero(&keys, sizeof keys);
    TC_secure_zero(derivation, sizeof derivation);
    return TC_SCP_ERROR;
  }
  memcpy(out, &keys, sizeof keys);
  TC_secure_zero(workspace, sizeof *workspace);
  TC_secure_zero(&keys, sizeof keys);
  TC_secure_zero(derivation, sizeof derivation);
  return TC_SCP_OK;
}

static int scp01_cryptogram_data(TC_bytes host, TC_bytes card, int host_cryptogram,
                                 uint8_t data[16])
{
  if (!tc_scp_span_is(host, 8) || !tc_scp_span_is(card, 8))
    return 0;
  memcpy(data, host_cryptogram ? card.data : host.data, 8);
  memcpy(data + 8, host_cryptogram ? host.data : card.data, 8);
  return 1;
}

TC_SCP_result tc_scp01_cryptogram(TC_SCP_TDEA_workspace* workspace, TC_bytes key, TC_bytes host,
                                  TC_bytes card, TC_buffer output, int host_cryptogram)
{
  uint8_t data[16];
  TC_bytes inputs[] = {key, host, card};
  TC_SCP_result result;
  if (!scp01_cryptogram_data(host, card, host_cryptogram, data))
    return TC_SCP_ARGUMENT;
  result = cryptogram_write(workspace, key, data, output, inputs, sizeof inputs / sizeof inputs[0]);
  TC_secure_zero(data, sizeof data);
  return result;
}

static TC_SCP_result tc_scp01_verify(TC_SCP_TDEA_workspace* workspace, TC_bytes key, TC_bytes host,
                                     TC_bytes card, TC_bytes cryptogram, int host_cryptogram)
{
  uint8_t data[16];
  const TC_bytes inputs[] = {key, host, card, cryptogram};
  TC_SCP_result result;
  if (!scp01_cryptogram_data(host, card, host_cryptogram, data))
    return TC_SCP_ARGUMENT;
  result =
      cryptogram_verify(workspace, key, data, cryptogram, inputs, sizeof inputs / sizeof inputs[0]);
  TC_secure_zero(data, sizeof data);
  return result;
}

#if TC_SCP01_ENABLE_CARD
TC_SCP_result TC_SCP01_card_cryptogram(TC_SCP_TDEA_workspace* workspace, TC_bytes key,
                                       TC_bytes host, TC_bytes card, TC_buffer output)
{
  return tc_scp01_cryptogram(workspace, key, host, card, output, 0);
}
#endif
#if TC_SCP01_ENABLE_HOST
TC_SCP_result TC_SCP01_host_cryptogram(TC_SCP_TDEA_workspace* workspace, TC_bytes key,
                                       TC_bytes host, TC_bytes card, TC_buffer output)
{
  return tc_scp01_cryptogram(workspace, key, host, card, output, 1);
}
TC_SCP_result TC_SCP01_card_cryptogram_verify(TC_SCP_TDEA_workspace* workspace, TC_bytes key,
                                              TC_bytes host, TC_bytes card, TC_bytes cryptogram)
{
  return tc_scp01_verify(workspace, key, host, card, cryptogram, 0);
}
#endif
#if TC_SCP01_ENABLE_CARD
TC_SCP_result TC_SCP01_host_cryptogram_verify(TC_SCP_TDEA_workspace* workspace, TC_bytes key,
                                              TC_bytes host, TC_bytes card, TC_bytes cryptogram)
{
  return tc_scp01_verify(workspace, key, host, card, cryptogram, 1);
}
#endif
void TC_SCP01_session_keys_clear(TC_SCP01_session_keys* keys)
{
  if (keys != NULL)
    TC_secure_zero(keys, sizeof *keys);
}
#endif
