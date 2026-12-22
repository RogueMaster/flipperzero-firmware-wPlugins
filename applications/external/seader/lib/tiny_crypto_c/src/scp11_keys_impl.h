/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */

#ifndef TC_SCP11_KEYS_IMPL_H
#define TC_SCP11_KEYS_IMPL_H

#ifndef TC_SCP11_IMPLEMENTATION
#error "Only scp11.c may include this implementation"
#endif

#define TC_SCP11_KEY_DATA_MAX (5u * 32u)

static TC_status scp11_x963_block(TC_bytes shared_secret, TC_bytes shared_info, uint32_t block,
                                  uint8_t digest[TC_SHA256_DIGESTLEN])
{
  struct TC_SHA256_ctx hash;
  uint8_t counter[4] = {(uint8_t)(block >> 24), (uint8_t)(block >> 16), (uint8_t)(block >> 8),
                        (uint8_t)block};
  TC_status status = TC_SHA256_init(&hash);
  if (status == TC_OK)
    status = TC_SHA256_update(&hash, shared_secret);
  if (status == TC_OK)
    status = TC_SHA256_update(&hash, (TC_bytes){counter, sizeof counter});
  if (status == TC_OK)
    status = TC_SHA256_update(&hash, shared_info);
  if (status == TC_OK)
    status = TC_SHA256_final(&hash, digest);
  else
    TC_SHA256_ctx_clear(&hash);
  TC_secure_zero(counter, sizeof counter);
  return status;
}

/* Stream the derived bytes across outputs without assembling the complete
 * key material in a temporary buffer. */
static TC_status scp11_x963_write(TC_bytes shared_secret, TC_bytes shared_info,
                                  const TC_buffer* outputs, size_t count)
{
  uint8_t digest[TC_SHA256_DIGESTLEN];
  size_t used = sizeof digest;
  uint32_t block = 1;
  for (size_t i = 0; i < count; ++i) {
    const TC_buffer output = outputs[i];
    size_t offset = 0;
    while (offset < output.capacity) {
      if (used == sizeof digest) {
        if (scp11_x963_block(shared_secret, shared_info, block++, digest) != TC_OK) {
          TC_secure_zero(digest, sizeof digest);
          return TC_ERROR;
        }
        used = 0;
      }
      size_t take = output.capacity - offset;
      if (take > sizeof digest - used)
        take = sizeof digest - used;
      memcpy(output.data + offset, digest + used, take);
      offset += take;
      used += take;
    }
  }
  TC_secure_zero(digest, sizeof digest);
  return TC_OK;
}

TC_SCP_result TC_SCP11_x963_sha256(TC_bytes shared_secret, TC_bytes shared_info, TC_buffer key_data)
{
  if (shared_secret.length == 0 || !scp11_span_valid(shared_secret) ||
      !scp11_span_valid(shared_info) || key_data.capacity == 0 ||
      !tc_internal_span_valid(key_data.data, key_data.capacity))
    return TC_SCP_ARGUMENT;
  if (key_data.capacity > TC_SCP11_KEY_DATA_MAX)
    return TC_SCP_LIMIT;
  if (!tc_internal_ranges_disjoint(key_data.data, key_data.capacity, shared_secret.data,
                                   shared_secret.length) ||
      !tc_internal_ranges_disjoint(key_data.data, key_data.capacity, shared_info.data,
                                   shared_info.length))
    return TC_SCP_ARGUMENT;

  if (scp11_x963_write(shared_secret, shared_info, &key_data, 1) != TC_OK) {
    TC_secure_zero(key_data.data, key_data.capacity);
    return TC_SCP_ERROR;
  }
  return TC_SCP_OK;
}

static TC_SCP_result scp11_shared_info_size(TC_SCP11_variant variant, const size_t lengths[3],
                                            size_t* required)
{
  const size_t id_count = lengths[0] == 0 ? 0 : (variant == TC_SCP11_C ? 2 : 3);
  size_t length = TC_SCP11_SHARED_INFO_PREFIX_BYTES;
  for (size_t i = 0; i < 3; ++i) {
    if ((lengths[i] != 0) != (i < id_count))
      return TC_SCP_INVALID;
    if (lengths[i] > UINT8_MAX)
      return TC_SCP_LIMIT;
    if (i < id_count)
      length += 1 + lengths[i];
  }
  /* At most three identifiers of 255 bytes and their length octets. */
  *required = length;
  return TC_SCP_OK;
}

TC_SCP_result TC_SCP11_handshake_scratch_size(TC_EC_curve curve, TC_SCP11_variant variant,
                                              size_t host_id_length, size_t sin_or_group_length,
                                              size_t sdin_length, size_t* required)
{
  if (required == NULL)
    return TC_SCP_ARGUMENT;
  const size_t width = tc_ec_scp11_coordinate_bytes(curve);
  if (width == 0 || !tc_scp11_variant_enabled(variant))
    return TC_SCP_UNSUPPORTED;
  const size_t lengths[] = {host_id_length, sin_or_group_length, sdin_length};
  size_t info_length;
  const TC_SCP_result result = scp11_shared_info_size(variant, lengths, &info_length);
  if (result != TC_SCP_OK)
    return result;
  if (width > (SIZE_MAX - info_length) / 2u)
    return TC_SCP_LIMIT;
  *required = 2 * width + info_length;
  return TC_SCP_OK;
}

TC_SCP_result TC_SCP11_shared_info_encode(const TC_SCP11_auth_parameters* parameters,
                                          TC_bytes sin_or_group, TC_bytes sdin, TC_buffer output,
                                          size_t* written)
{
  size_t length;
  size_t i;
  if (parameters == NULL || written == NULL ||
      !tc_internal_span_valid(output.data, output.capacity))
    return TC_SCP_ARGUMENT;
  if (!tc_scp11_variant_enabled(parameters->variant))
    return TC_SCP_UNSUPPORTED;
  if (!scp11_auth_parameters_valid(parameters))
    return TC_SCP_INVALID;
  if (!TC_AES_WIDTH_ALLOWED(TC_SCP11_AES_MASK, parameters->key_length))
    return TC_SCP_UNSUPPORTED;
  const TC_bytes ids[] = {parameters->host_id, sin_or_group, sdin};
  const size_t lengths[] = {ids[0].length, ids[1].length, ids[2].length};
  const TC_bytes parameter_bytes = {(const uint8_t*)parameters, sizeof *parameters};
  const TC_bytes count = {(const uint8_t*)written, sizeof *written};
  const TC_bytes wire = {output.data, output.capacity};
  if (!scp11_disjoint(wire, parameter_bytes) || !scp11_disjoint(count, parameter_bytes) ||
      !scp11_disjoint(wire, count))
    return TC_SCP_ARGUMENT;
  for (i = 0; i < sizeof ids / sizeof ids[0]; ++i)
    if (!scp11_span_valid(ids[i]) || !scp11_disjoint(wire, ids[i]) ||
        !scp11_disjoint(count, ids[i]))
      return TC_SCP_ARGUMENT;
  const TC_SCP_result result = scp11_shared_info_size(parameters->variant, lengths, &length);
  if (result != TC_SCP_OK)
    return result;
  if (output.capacity < length)
    return TC_SCP_LIMIT;
  output.data[0] = parameters->key_usage;
  output.data[1] = 0x88;
  output.data[2] = parameters->key_length;
  size_t offset = TC_SCP11_SHARED_INFO_PREFIX_BYTES;
  for (i = 0; i < sizeof ids / sizeof ids[0] && lengths[i] != 0; ++i) {
    output.data[offset++] = (uint8_t)ids[i].length;
    memcpy(output.data + offset, ids[i].data, ids[i].length);
    offset += ids[i].length;
  }
  *written = length;
  return TC_SCP_OK;
}

static int scp11_key_buffers_valid(const TC_SCP11_session_keys* keys,
                                   const TC_SCP11_session_keys* owner)
{
  const TC_buffer buffers[5] = {keys->receipt, keys->encryption, keys->command_mac,
                                keys->response_mac, keys->data_encryption};
  size_t i;
  size_t j;
  if (keys->key_length != 16 && keys->key_length != 24 && keys->key_length != 32)
    return 0;
  for (i = 0; i < 5; ++i) {
    if (buffers[i].capacity != keys->key_length ||
        !tc_internal_span_valid(buffers[i].data, buffers[i].capacity) ||
        !scp11_disjoint((TC_bytes){buffers[i].data, buffers[i].capacity},
                        (TC_bytes){(const uint8_t*)owner, sizeof *owner}))
      return 0;
    for (j = i + 1; j < 5; ++j)
      if (!tc_internal_ranges_disjoint(buffers[i].data, buffers[i].capacity, buffers[j].data,
                                       buffers[j].capacity))
        return 0;
  }
  return 1;
}

TC_SCP_result TC_SCP11_session_keys_init(TC_SCP11_session_keys* keys, TC_buffer receipt,
                                         TC_buffer encryption, TC_buffer command_mac,
                                         TC_buffer response_mac, TC_buffer data_encryption)
{
  TC_SCP11_session_keys candidate;
  if (keys == NULL)
    return TC_SCP_ARGUMENT;
  candidate.receipt = receipt;
  candidate.encryption = encryption;
  candidate.command_mac = command_mac;
  candidate.response_mac = response_mac;
  candidate.data_encryption = data_encryption;
  candidate.key_length = receipt.capacity;
  if (!scp11_key_buffers_valid(&candidate, keys))
    return TC_SCP_ARGUMENT;
  if (!TC_AES_WIDTH_ALLOWED(TC_SCP11_AES_MASK, candidate.key_length))
    return TC_SCP_UNSUPPORTED;
  *keys = candidate;
  TC_secure_zero(keys->receipt.data, keys->receipt.capacity);
  TC_secure_zero(keys->encryption.data, keys->encryption.capacity);
  TC_secure_zero(keys->command_mac.data, keys->command_mac.capacity);
  TC_secure_zero(keys->response_mac.data, keys->response_mac.capacity);
  TC_secure_zero(keys->data_encryption.data, keys->data_encryption.capacity);
  return TC_SCP_OK;
}

void TC_SCP11_session_keys_clear(TC_SCP11_session_keys* keys)
{
  if (keys == NULL)
    return;
  if (scp11_key_buffers_valid(keys, keys)) {
    TC_secure_zero(keys->receipt.data, keys->receipt.capacity);
    TC_secure_zero(keys->encryption.data, keys->encryption.capacity);
    TC_secure_zero(keys->command_mac.data, keys->command_mac.capacity);
    TC_secure_zero(keys->response_mac.data, keys->response_mac.capacity);
    TC_secure_zero(keys->data_encryption.data, keys->data_encryption.capacity);
  }
}

static TC_SCP_result scp11_derive_key_data(TC_bytes shared_secret, TC_bytes shared_info,
                                           TC_SCP11_session_keys* keys)
{
  const TC_buffer outputs[] = {keys->receipt, keys->encryption, keys->command_mac,
                               keys->response_mac, keys->data_encryption};
  if (scp11_x963_write(shared_secret, shared_info, outputs, sizeof outputs / sizeof outputs[0]) ==
      TC_OK)
    return TC_SCP_OK;
  TC_SCP11_session_keys_clear(keys);
  return TC_SCP_ERROR;
}

static int scp11_derivation_buffers_disjoint(const TC_SCP11_session_keys* keys,
                                             TC_EC_workspace* workspace, TC_work_budget* work,
                                             TC_buffer scratch, const TC_bytes* inputs,
                                             size_t input_count)
{
  const TC_bytes writable[] = {
      {(const uint8_t*)keys, sizeof *keys},
      {(const uint8_t*)workspace, sizeof *workspace},
      {(const uint8_t*)work, sizeof *work},
      {scratch.data, scratch.capacity},
      {keys->receipt.data, keys->key_length},
      {keys->encryption.data, keys->key_length},
      {keys->command_mac.data, keys->key_length},
      {keys->response_mac.data, keys->key_length},
      {keys->data_encryption.data, keys->key_length},
  };
  return tc_internal_writes_disjoint(writable, sizeof writable / sizeof writable[0], inputs,
                                     input_count);
}

TC_SCP_result TC_SCP11_session_keys_derive(const TC_SCP11_key_agreement_request* request,
                                           TC_SCP11_session_keys* keys, TC_EC_workspace* workspace,
                                           TC_work_budget* work, TC_buffer scratch)
{
  if (request == NULL)
    return TC_SCP_ARGUMENT;
  TC_bytes first_private;
  TC_bytes second_private;
  TC_bytes first_public;
  TC_bytes second_public;
  size_t width = tc_ec_scp11_coordinate_bytes(request->curve);
  TC_EC_result ec_result;

  if (keys == NULL || workspace == NULL || work == NULL || !scp11_key_buffers_valid(keys, keys) ||
      !scp11_span_valid(request->local_static_private) ||
      !scp11_span_valid(request->local_ephemeral_private) ||
      !scp11_span_valid(request->peer_static_public) ||
      !scp11_span_valid(request->peer_ephemeral_public) ||
      !scp11_span_valid(request->shared_info) ||
      !tc_internal_span_valid(scratch.data, scratch.capacity))
    return TC_SCP_ARGUMENT;
  if (!tc_scp11_variant_enabled(request->variant))
    return TC_SCP_UNSUPPORTED;
  if (request->role != TC_SCP_ROLE_HOST && request->role != TC_SCP_ROLE_CARD)
    return TC_SCP_ARGUMENT;
  if (!tc_scp11_role_enabled(request->role) ||
      !TC_AES_WIDTH_ALLOWED(TC_SCP11_AES_MASK, keys->key_length) || width == 0)
    return TC_SCP_UNSUPPORTED;
  if (scratch.capacity < 2 * width)
    return TC_SCP_LIMIT;
  if (!scp11_derivation_buffers_disjoint(keys, workspace, work, scratch,
                                         (TC_bytes[]){request->local_static_private,
                                                      request->local_ephemeral_private,
                                                      request->peer_static_public,
                                                      request->peer_ephemeral_public,
                                                      request->shared_info,
                                                      {(const uint8_t*)request, sizeof *request}},
                                         6))
    return TC_SCP_ARGUMENT;

  first_private = request->local_ephemeral_private;
  first_public = request->peer_ephemeral_public;
  second_private = request->local_static_private;
  second_public = request->peer_static_public;
  if (request->variant == TC_SCP11_B) {
    if (request->role == TC_SCP_ROLE_HOST) {
      second_private = request->local_ephemeral_private;
    } else {
      second_public = request->peer_ephemeral_public;
    }
  } else if (request->variant == TC_SCP11_C) {
    if (request->role == TC_SCP_ROLE_HOST) {
      first_public = request->peer_static_public;
    } else {
      first_private = request->local_static_private;
    }
  }

  ec_result = TC_ECDH(request->curve, first_private, first_public, (TC_buffer){scratch.data, width},
                      workspace, work);
  if (ec_result != TC_EC_OK)
    goto fail;
  ec_result = TC_ECDH(request->curve, second_private, second_public,
                      (TC_buffer){scratch.data + width, width}, workspace, work);
  if (ec_result != TC_EC_OK)
    goto fail;
  if (scp11_derive_key_data((TC_bytes){scratch.data, 2 * width}, request->shared_info, keys) !=
      TC_SCP_OK) {
    TC_secure_zero(scratch.data, scratch.capacity);
    return TC_SCP_ERROR;
  }
  TC_secure_zero(scratch.data, scratch.capacity);
  return TC_SCP_OK;

fail:
  TC_secure_zero(scratch.data, scratch.capacity);
  TC_SCP11_session_keys_clear(keys);
  if (ec_result == TC_EC_LIMIT)
    return TC_SCP_LIMIT;
  if (ec_result == TC_EC_UNSUPPORTED)
    return TC_SCP_UNSUPPORTED;
  if (ec_result == TC_EC_ARGUMENT)
    return TC_SCP_ARGUMENT;
  return TC_SCP_INVALID;
}

#endif
