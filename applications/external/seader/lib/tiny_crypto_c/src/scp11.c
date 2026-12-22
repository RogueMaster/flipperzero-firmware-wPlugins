/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */

#include <string.h>
#include <tiny_crypto/aes_dynamic.h>
#include <tiny_crypto/hash.h>
#include <tiny_crypto/scp.h>
#include "internal.h"
#include "calendar_internal.h"
#include "scp_buffer_internal.h"
#include "tlv_internal.h"

#if TC_SCP_ENABLE_11
#include "scp11_internal.h"
#include "pki_internal.h"
#include "pki_budget_internal.h"
#include "ec_internal.h"

#define TC_SCP11_SHARED_INFO_PREFIX_BYTES 3u

TC_SCP_result TC_SCP11_implementation_parse(TC_bytes encoded, TC_SCP11_implementation* out)
{
  uint8_t first;
  uint8_t second;
  if (out == NULL)
    return TC_SCP_ARGUMENT;
  if (!tc_internal_span_valid(encoded.data, encoded.length) ||
      (encoded.length != 1 && encoded.length != 2)) {
    *out = (TC_SCP11_implementation){0};
    return TC_SCP_ARGUMENT;
  }
  first = encoded.data[0];
  second = encoded.length == 2 ? encoded.data[1] : 0;
  *out = (TC_SCP11_implementation){0};

  /* ISO OID continuation is encoded in the high bit of each octet. */
  if (((first & 0x80u) != 0) != (encoded.length == 2) || (second & 0x80u))
    return TC_SCP_INVALID;
  if (second & 0x78u)
    return TC_SCP_UNSUPPORTED;
  if (!(first & 0x13u) || (second & 0x06u) == 0x04u)
    return TC_SCP_INVALID;
  if (((first & 0x20u) && !(first & 0x10u)) || ((second & 0x01u) && !(first & 0x01u)))
    return TC_SCP_INVALID;

  out->mode = (first & 0x40u) ? TC_SCP03_S16 : TC_SCP03_S8;
  out->variants = (first & 0x01u ? TC_SCP11_SUPPORT_A : 0) |
                  (first & 0x02u ? TC_SCP11_SUPPORT_B : 0) |
                  (first & 0x10u ? TC_SCP11_SUPPORT_C : 0);
  out->capabilities =
      (first & 0x04u ? TC_SCP11_PERSISTENT_OCE_KEY : 0) |
      (first & 0x08u ? TC_SCP11_CERTIFICATE_CHAIN : 0) | (first & 0x20u ? TC_SCP11_BF20_C : 0) |
      (second & 0x01u ? TC_SCP11_BF20_A : 0) | (second & 0x02u ? TC_SCP11_X509_CERTIFICATES : 0) |
      (second & 0x04u ? 0 : TC_SCP11_GP_CERTIFICATES);
  return TC_SCP_OK;
}

static int scp11_span_valid(TC_bytes span)
{
  return tc_internal_span_valid(span.data, span.length);
}

static int scp11_disjoint(TC_bytes first, TC_bytes second)
{
  return tc_internal_ranges_disjoint(first.data, first.length, second.data, second.length);
}

static int scp11_take_tlv(TC_bytes* input, TC_TLV_element* element)
{
  const TC_TLV_limits limits = {input->length, input->length, 1, 1};
  if (tc_tlv_read_definite(*input, TC_TLV_ISO7816, &limits, element) != TC_TLV_OK)
    return 0;
  input->data += element->encoded.length;
  input->length -= element->encoded.length;
  return 1;
}

static int scp11_take_field(TC_bytes* input, uint32_t tag, TC_bytes* value)
{
  TC_TLV_element element;
  if (!scp11_take_tlv(input, &element) || !tc_tlv_tag_is(&element, tag))
    return 0;
  *value = element.value;
  return 1;
}

static int scp11_auth_parameters_valid(const TC_SCP11_auth_parameters* parameters)
{
  const uint8_t usage = parameters->key_usage;
  const uint8_t length = parameters->key_length;
  return (usage == 0x34 || usage == 0x3c ||
          (parameters->variant == TC_SCP11_C && (usage == 0x1c || usage == 0x74))) &&
         (length == 16 || length == 24 || length == 32) && parameters->key_version <= 127 &&
         ((parameters->ca_klcc_id.length != 0) ==
          (parameters->variant != TC_SCP11_B && parameters->key_version == 0));
}

/* Keep one selectable source for embedded builds. Each private unit owns its public definitions. */
#define TC_SCP11_IMPLEMENTATION
#include "scp11_certificates_impl.h"
#include "scp11_authorizations_impl.h"
#include "scp11_authentication_impl.h"
#include "scp11_keys_impl.h"
#undef TC_SCP11_IMPLEMENTATION

static TC_status scp11_cmac_public_key(TC_AES_dynamic_CMAC* cmac, TC_bytes public_key)
{
  uint8_t header[5];
  size_t header_length;
  if (public_key.length > 0xffu)
    return TC_ERROR;
  header_length = scp11_point_header(header, public_key.length);
  if (TC_AES_dynamic_CMAC_update(cmac, (TC_bytes){header, header_length}) != TC_OK)
    return TC_ERROR;
  return TC_AES_dynamic_CMAC_update(cmac, public_key);
}

TC_SCP_result TC_SCP11_receipt(TC_bytes receipt_key, TC_bytes crt_tlv,
                               TC_bytes oce_ephemeral_public, TC_bytes sd_public, TC_buffer receipt)
{
  TC_AES_dynamic_CMAC cmac;
  uint8_t tag[TC_AES_BLOCKLEN];
  TC_status status;
  if (!scp11_span_valid(receipt_key) || !scp11_span_valid(crt_tlv) ||
      !scp11_span_valid(oce_ephemeral_public) || !scp11_span_valid(sd_public))
    return TC_SCP_ARGUMENT;
  const TC_SCP_result checked = tc_scp_output_check(receipt, sizeof tag);
  if (checked != TC_SCP_OK)
    return checked;
  if ((receipt_key.length != 16 && receipt_key.length != 24 && receipt_key.length != 32) ||
      crt_tlv.length < 2 || crt_tlv.data[0] != 0xa6 || oce_ephemeral_public.length < 2 ||
      sd_public.length != oce_ephemeral_public.length || oce_ephemeral_public.data[0] != 0x04 ||
      sd_public.data[0] != 0x04)
    return TC_SCP_INVALID;
  if (!TC_AES_WIDTH_ALLOWED(TC_SCP11_AES_MASK, receipt_key.length))
    return TC_SCP_UNSUPPORTED;
  if (!tc_internal_ranges_disjoint(receipt.data, sizeof tag, receipt_key.data,
                                   receipt_key.length) ||
      !tc_internal_ranges_disjoint(receipt.data, sizeof tag, crt_tlv.data, crt_tlv.length) ||
      !tc_internal_ranges_disjoint(receipt.data, sizeof tag, oce_ephemeral_public.data,
                                   oce_ephemeral_public.length) ||
      !tc_internal_ranges_disjoint(receipt.data, sizeof tag, sd_public.data, sd_public.length))
    return TC_SCP_ARGUMENT;

  status = TC_AES_dynamic_CMAC_init(&cmac, receipt_key);
  if (status == TC_OK)
    status = TC_AES_dynamic_CMAC_update(&cmac, crt_tlv);
  if (status == TC_OK)
    status = scp11_cmac_public_key(&cmac, oce_ephemeral_public);
  if (status == TC_OK)
    status = scp11_cmac_public_key(&cmac, sd_public);
  if (status == TC_OK)
    status = TC_AES_dynamic_CMAC_final(&cmac, (TC_buffer){tag, sizeof tag});
  else
    TC_AES_dynamic_CMAC_clear(&cmac);
  if (status == TC_OK)
    memcpy(receipt.data, tag, sizeof tag);
  else
    TC_secure_zero(receipt.data, sizeof tag);
  TC_secure_zero(tag, sizeof tag);
  return status == TC_OK ? TC_SCP_OK : TC_SCP_ERROR;
}

TC_SCP_result TC_SCP11_receipt_verify(TC_bytes receipt_key, TC_bytes crt_tlv,
                                      TC_bytes oce_ephemeral_public, TC_bytes sd_public,
                                      TC_bytes receipt)
{
  uint8_t expected[TC_AES_BLOCKLEN];
  TC_SCP_result result;
  if (receipt.length != sizeof expected || !scp11_span_valid(receipt))
    return TC_SCP_ARGUMENT;
  result = TC_SCP11_receipt(receipt_key, crt_tlv, oce_ephemeral_public, sd_public,
                            (TC_buffer){expected, sizeof expected});
  if (result != TC_SCP_OK) {
    TC_secure_zero(expected, sizeof expected);
    return result;
  }
  return tc_internal_verify_tag(TC_OK, expected, sizeof expected, receipt.data, receipt.length);
}

#if TC_SCP11_ENABLE_HOST
TC_SCP_result TC_SCP11_host_confirm(const TC_SCP11_configuration* configuration,
                                    const TC_SCP11_host_confirm_request* request,
                                    TC_SCP11_session_keys* keys, TC_EC_workspace* workspace,
                                    TC_work_budget* work, TC_buffer scratch,
                                    TC_bytes* verified_receipt)
{
  if (configuration == NULL || request == NULL)
    return TC_SCP_ARGUMENT;
  TC_SCP11_auth_command sent;
  TC_SCP11_auth_response received;
  TC_SCP_result result;
  const size_t secret_length = 2 * tc_ec_scp11_coordinate_bytes(configuration->curve);
  size_t info_length;
  const TC_bytes inputs[] = {
      {(const uint8_t*)configuration, sizeof *configuration},
      {(const uint8_t*)request, sizeof *request},
      request->command,
      request->response,
      request->trusted_sd_public,
      request->local_static_private,
      request->local_ephemeral_private,
      configuration->sin_or_group,
      configuration->sdin,
      {(const uint8_t*)verified_receipt, verified_receipt ? sizeof *verified_receipt : 0}};
  const size_t count = sizeof inputs / sizeof inputs[0];

  if (keys == NULL || workspace == NULL || work == NULL || !scp11_key_buffers_valid(keys, keys) ||
      !tc_internal_span_valid(scratch.data, scratch.capacity) ||
      !scp11_derivation_buffers_disjoint(keys, workspace, work, scratch, inputs, count))
    return TC_SCP_ARGUMENT;
  if (verified_receipt)
    for (size_t i = 0; i + 1 < count; ++i)
      if (!scp11_disjoint(inputs[count - 1], inputs[i]))
        return TC_SCP_ARGUMENT;
  TC_SCP11_session_keys_clear(keys);
  if (secret_length == 0)
    return TC_SCP_UNSUPPORTED;
  if (scratch.capacity < secret_length + TC_SCP11_SHARED_INFO_PREFIX_BYTES)
    return TC_SCP_LIMIT;

  result = TC_SCP11_auth_command_parse(configuration->curve, configuration->key_version,
                                       request->command, &sent);
  if (result != TC_SCP_OK)
    return result;
  result = TC_SCP11_auth_response_parse(configuration->curve, request->response, &received);
  if (result != TC_SCP_OK)
    return result;
  if (keys->key_length != sent.parameters.key_length ||
      request->trusted_sd_public.length != received.sd_public.length ||
      request->trusted_sd_public.data[0] != 0x04)
    return TC_SCP_INVALID;
  if (sent.parameters.variant == TC_SCP11_C &&
      memcmp(request->trusted_sd_public.data, received.sd_public.data,
             request->trusted_sd_public.length) != 0)
    return TC_SCP_INVALID;

  uint8_t* info = scratch.data + secret_length;
  result = TC_SCP11_shared_info_encode(
      &sent.parameters, configuration->sin_or_group, configuration->sdin,
      (TC_buffer){info, scratch.capacity - secret_length}, &info_length);
  if (result != TC_SCP_OK)
    return result;
  result = TC_SCP11_session_keys_derive(
      &(TC_SCP11_key_agreement_request){.variant = sent.parameters.variant,
                                        .role = TC_SCP_ROLE_HOST,
                                        .curve = configuration->curve,
                                        .local_static_private = request->local_static_private,
                                        .local_ephemeral_private = request->local_ephemeral_private,
                                        .peer_static_public = request->trusted_sd_public,
                                        .peer_ephemeral_public = received.sd_public,
                                        .shared_info = (TC_bytes){info, info_length}},
      keys, workspace, work, (TC_buffer){scratch.data, secret_length});
  if (result == TC_SCP_OK) {
    result =
        TC_SCP11_receipt_verify((TC_bytes){keys->receipt.data, keys->key_length}, sent.crt,
                                sent.oce_ephemeral_public, received.sd_public, received.receipt);
  }
  TC_secure_zero(scratch.data, scratch.capacity);
  if (result == TC_SCP_OK) {
    if (verified_receipt)
      *verified_receipt = received.receipt;
    TC_secure_zero(keys->receipt.data, keys->key_length);
  } else
    TC_SCP11_session_keys_clear(keys);
  return result;
}
#endif

#if TC_SCP11_ENABLE_CARD
TC_SCP_result TC_SCP11_card_reply(const TC_SCP11_configuration* configuration,
                                  const TC_SCP11_card_reply_request* request,
                                  TC_SCP11_session_keys* keys, TC_EC_workspace* workspace,
                                  TC_work_budget* work, TC_buffer scratch,
                                  TC_SCP11_card_response* response)
{
  if (configuration == NULL || request == NULL || response == NULL)
    return TC_SCP_ARGUMENT;
  TC_SCP11_auth_command received;
  TC_SCP_result result;
  const size_t secret_length = 2 * tc_ec_scp11_coordinate_bytes(configuration->curve);
  size_t info_length;
  const TC_buffer output = response->output;
  const TC_bytes wire = {output.data, output.capacity};
  const TC_bytes descriptor = {(const uint8_t*)response, sizeof *response};
  const TC_bytes inputs[] = {{(const uint8_t*)configuration, sizeof *configuration},
                             {(const uint8_t*)request, sizeof *request},
                             request->command,
                             request->peer_static_public,
                             request->local_static_private,
                             request->local_ephemeral_private,
                             request->local_public,
                             configuration->sin_or_group,
                             configuration->sdin,
                             wire,
                             descriptor};
  if (keys == NULL || workspace == NULL || work == NULL || !scp11_key_buffers_valid(keys, keys) ||
      !tc_internal_span_valid(scratch.data, scratch.capacity) ||
      !scp11_derivation_buffers_disjoint(keys, workspace, work, scratch, inputs,
                                         sizeof inputs / sizeof inputs[0]) ||
      !scp11_disjoint(wire, descriptor))
    return TC_SCP_ARGUMENT;
  for (size_t i = 0; i < sizeof inputs / sizeof inputs[0] - 2; ++i)
    if (!scp11_disjoint(wire, inputs[i]) || !scp11_disjoint(descriptor, inputs[i]))
      return TC_SCP_ARGUMENT;

  TC_SCP11_session_keys_clear(keys);
  if (secret_length == 0)
    return TC_SCP_UNSUPPORTED;
  if (scratch.capacity < secret_length + TC_SCP11_SHARED_INFO_PREFIX_BYTES)
    return TC_SCP_LIMIT;
  if (request->local_public.length != secret_length + 1 || request->local_public.data[0] != 0x04)
    return TC_SCP_INVALID;
  const size_t response_length = TC_SCP11_auth_response_size(configuration->curve);
  if (output.capacity < response_length)
    return TC_SCP_LIMIT;
  result = TC_SCP11_auth_command_parse(configuration->curve, configuration->key_version,
                                       request->command, &received);
  if (result != TC_SCP_OK)
    return result;
  if (keys->key_length != received.parameters.key_length)
    return TC_SCP_INVALID;

  uint8_t* info = scratch.data + secret_length;
  result = TC_SCP11_shared_info_encode(
      &received.parameters, configuration->sin_or_group, configuration->sdin,
      (TC_buffer){info, scratch.capacity - secret_length}, &info_length);
  if (result != TC_SCP_OK)
    return result;
  result = TC_SCP11_session_keys_derive(
      &(TC_SCP11_key_agreement_request){.variant = received.parameters.variant,
                                        .role = TC_SCP_ROLE_CARD,
                                        .curve = configuration->curve,
                                        .local_static_private = request->local_static_private,
                                        .local_ephemeral_private = request->local_ephemeral_private,
                                        .peer_static_public = request->peer_static_public,
                                        .peer_ephemeral_public = received.oce_ephemeral_public,
                                        .shared_info = (TC_bytes){info, info_length}},
      keys, workspace, work, (TC_buffer){scratch.data, secret_length});
  uint8_t receipt[TC_AES_BLOCKLEN];
  if (result == TC_SCP_OK)
    result = TC_SCP11_receipt((TC_bytes){keys->receipt.data, keys->key_length}, received.crt,
                              received.oce_ephemeral_public, request->local_public,
                              (TC_buffer){receipt, sizeof receipt});
  size_t written = 0;
  TC_bytes encoded_receipt = {NULL, 0};
  if (result == TC_SCP_OK)
    result = scp11_auth_response_encode(configuration->curve, request->local_public,
                                        (TC_bytes){receipt, sizeof receipt}, output, &written,
                                        &encoded_receipt);
  TC_secure_zero(receipt, sizeof receipt);
  TC_secure_zero(scratch.data, scratch.capacity);
  if (result == TC_SCP_OK) {
    response->encoded = (TC_bytes){output.data, written};
    response->receipt = encoded_receipt;
    TC_secure_zero(keys->receipt.data, keys->key_length);
  } else
    TC_SCP11_session_keys_clear(keys);
  return result;
}
#endif
#endif
