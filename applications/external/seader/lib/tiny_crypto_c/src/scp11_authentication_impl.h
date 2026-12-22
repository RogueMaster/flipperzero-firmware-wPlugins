/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */

#ifndef TC_SCP11_AUTHENTICATION_IMPL_H
#define TC_SCP11_AUTHENTICATION_IMPL_H

#ifndef TC_SCP11_IMPLEMENTATION
#error "Only scp11.c may include this implementation"
#endif

static size_t scp11_point_header(uint8_t header[5], size_t length)
{
  static const uint8_t tag[] = {0x5f, 0x49};
  return (size_t)(tc_tlv_header_write(header, tag, sizeof tag, length) - header);
}

static const uint8_t scp11_receipt_header[] = {0x86, TC_AES_BLOCKLEN};

size_t TC_SCP11_auth_response_size(TC_EC_curve curve)
{
  const size_t width = tc_ec_scp11_coordinate_bytes(curve);
  if (width == 0)
    return 0;
  const size_t point_length = 1 + 2 * width;
  return tc_tlv_header_size(2, point_length) + point_length + sizeof scp11_receipt_header +
         TC_AES_BLOCKLEN;
}

static TC_SCP_result scp11_auth_response_encode(TC_EC_curve curve, TC_bytes sd_public,
                                                TC_bytes receipt, TC_buffer output, size_t* written,
                                                TC_bytes* encoded_receipt)
{
  uint8_t header[5];
  size_t width = tc_ec_scp11_coordinate_bytes(curve);
  size_t header_length;
  size_t point_end;
  size_t total;
  if (written == NULL || !scp11_span_valid(sd_public) || !scp11_span_valid(receipt) ||
      !tc_internal_span_valid(output.data, output.capacity))
    return TC_SCP_ARGUMENT;
  if (width == 0)
    return TC_SCP_UNSUPPORTED;
  if (sd_public.length != 1 + 2 * width || sd_public.data[0] != 0x04 ||
      receipt.length != TC_AES_BLOCKLEN)
    return TC_SCP_INVALID;
  header_length = scp11_point_header(header, sd_public.length);
  point_end = header_length + sd_public.length;
  total = TC_SCP11_auth_response_size(curve);
  if (output.capacity < total)
    return TC_SCP_LIMIT;

  const TC_bytes wire = {output.data, total};
  const TC_bytes count = {(const uint8_t*)written, sizeof *written};
  if (!scp11_disjoint(wire, sd_public) || !scp11_disjoint(wire, receipt) ||
      !scp11_disjoint(wire, count) || !scp11_disjoint(count, sd_public) ||
      !scp11_disjoint(count, receipt))
    return TC_SCP_ARGUMENT;
  memcpy(output.data, header, header_length);
  memcpy(output.data + header_length, sd_public.data, sd_public.length);
  memcpy(output.data + point_end, scp11_receipt_header, sizeof scp11_receipt_header);
  uint8_t* encoded = output.data + point_end + sizeof scp11_receipt_header;
  memcpy(encoded, receipt.data, receipt.length);
  *written = total;
  if (encoded_receipt)
    *encoded_receipt = (TC_bytes){encoded, receipt.length};
  return TC_SCP_OK;
}

TC_SCP_result TC_SCP11_auth_response_data(TC_EC_curve curve, TC_bytes sd_public, TC_bytes receipt,
                                          TC_buffer output, size_t* written)
{
  return scp11_auth_response_encode(curve, sd_public, receipt, output, written, NULL);
}

TC_SCP_result TC_SCP11_auth_response_parse(TC_EC_curve curve, TC_bytes input,
                                           TC_SCP11_auth_response* out)
{
  uint8_t header[5];
  size_t width = tc_ec_scp11_coordinate_bytes(curve);
  size_t point_length;
  size_t header_length;
  size_t point_end;
  if (out == NULL || !scp11_span_valid(input) ||
      !scp11_disjoint(input, (TC_bytes){(const uint8_t*)out, sizeof *out}))
    return TC_SCP_ARGUMENT;
  if (width == 0)
    return TC_SCP_UNSUPPORTED;
  point_length = 1 + 2 * width;
  header_length = scp11_point_header(header, point_length);
  point_end = header_length + point_length;
  if (input.length != point_end + sizeof scp11_receipt_header + TC_AES_BLOCKLEN ||
      memcmp(input.data, header, header_length) != 0 || input.data[header_length] != 0x04 ||
      memcmp(input.data + point_end, scp11_receipt_header, sizeof scp11_receipt_header) != 0)
    return TC_SCP_INVALID;
  out->sd_public = (TC_bytes){input.data + header_length, point_length};
  out->receipt = (TC_bytes){input.data + point_end + sizeof scp11_receipt_header, TC_AES_BLOCKLEN};
  return TC_SCP_OK;
}

TC_SCP_result TC_SCP11_auth_command_parse(TC_EC_curve curve, uint8_t key_version, TC_bytes input,
                                          TC_SCP11_auth_command* out)
{
  TC_SCP11_auth_command parsed = {0};
  TC_bytes fields;
  TC_bytes point = input;
  uint8_t header[5];
  const size_t width = tc_ec_scp11_coordinate_bytes(curve);
  size_t header_length;
  if (out == NULL || !scp11_span_valid(input) ||
      !scp11_disjoint(input, (TC_bytes){(const uint8_t*)out, sizeof *out}))
    return TC_SCP_ARGUMENT;
  if (width == 0)
    return TC_SCP_UNSUPPORTED;
  if (!scp11_take_field(&point, 0xa6, &fields))
    return TC_SCP_INVALID;
  parsed.crt = (TC_bytes){input.data, input.length - point.length};
  header_length = scp11_point_header(header, 1 + 2 * width);
  if (point.length != header_length + 1 + 2 * width ||
      memcmp(point.data, header, header_length) != 0 || point.data[header_length] != 0x04)
    return TC_SCP_INVALID;
  parsed.oce_ephemeral_public = (TC_bytes){point.data + header_length, 1 + 2 * width};

  TC_bytes value;
  if (!scp11_take_field(&fields, 0x90, &value) || value.length != 2 || value.data[0] != 0x11 ||
      (value.data[1] & 0xf8u))
    return TC_SCP_INVALID;
  const uint8_t wire_parameters = value.data[1];
  switch (wire_parameters & 3u) {
  case 0:
    parsed.parameters.variant = TC_SCP11_B;
    break;
  case 1:
    parsed.parameters.variant = TC_SCP11_A;
    break;
  case 3:
    parsed.parameters.variant = TC_SCP11_C;
    break;
  default:
    return TC_SCP_INVALID;
  }
  if (!scp11_take_field(&fields, 0x95, &value) || value.length != 1)
    return TC_SCP_INVALID;
  parsed.parameters.key_usage = value.data[0];
  if (!scp11_take_field(&fields, 0x80, &value) || value.length != 1 || value.data[0] != 0x88 ||
      !scp11_take_field(&fields, 0x81, &value) || value.length != 1)
    return TC_SCP_INVALID;
  parsed.parameters.key_length = value.data[0];
  parsed.parameters.key_version = key_version;

  if ((wire_parameters & 4u) &&
      (!scp11_take_field(&fields, 0x84, &parsed.parameters.host_id) ||
       parsed.parameters.host_id.length == 0 || parsed.parameters.host_id.length > 255))
    return TC_SCP_INVALID;
  if (fields.length != 0 &&
      (!scp11_take_field(&fields, 0x42, &parsed.parameters.ca_klcc_id) ||
       parsed.parameters.ca_klcc_id.length == 0 || parsed.parameters.ca_klcc_id.length > 255))
    return TC_SCP_INVALID;
  if (fields.length != 0 || !scp11_auth_parameters_valid(&parsed.parameters))
    return TC_SCP_INVALID;
  if (!tc_scp11_variant_enabled(parsed.parameters.variant) ||
      !TC_AES_WIDTH_ALLOWED(TC_SCP11_AES_MASK, parsed.parameters.key_length))
    return TC_SCP_UNSUPPORTED;
  *out = parsed;
  return TC_SCP_OK;
}

static int scp11_auth_storage_valid(const TC_SCP11_auth_parameters* parameters, TC_bytes point,
                                    TC_buffer output, size_t* written, size_t* crt_length)
{
  if (!parameters || !written || !crt_length)
    return 0;
  const TC_bytes inputs[] = {{(const uint8_t*)parameters, sizeof *parameters},
                             point,
                             parameters->host_id,
                             parameters->ca_klcc_id};
  const TC_bytes outputs[] = {{output.data, output.capacity},
                              {(const uint8_t*)written, sizeof *written},
                              {(const uint8_t*)crt_length, sizeof *crt_length}};
  return tc_internal_writes_disjoint(outputs, sizeof outputs / sizeof outputs[0], inputs,
                                     sizeof inputs / sizeof inputs[0]);
}

static TC_SCP_result scp11_auth_variant(TC_EC_curve curve,
                                        const TC_SCP11_auth_parameters* parameters, TC_bytes point,
                                        uint8_t* variant)
{
  const size_t width = tc_ec_scp11_coordinate_bytes(curve);
  if (!width || !tc_scp11_variant_enabled(parameters->variant))
    return TC_SCP_UNSUPPORTED;
  if (!scp11_auth_parameters_valid(parameters) || point.length != 1 + 2 * width ||
      point.data[0] != 0x04)
    return TC_SCP_INVALID;
  if (!TC_AES_WIDTH_ALLOWED(TC_SCP11_AES_MASK, parameters->key_length))
    return TC_SCP_UNSUPPORTED;
  if (parameters->host_id.length > 255 || parameters->ca_klcc_id.length > 255)
    return TC_SCP_LIMIT;
  switch (parameters->variant) {
  case TC_SCP11_A:
    *variant = 1;
    break;
  case TC_SCP11_B:
    *variant = 0;
    break;
  case TC_SCP11_C:
    *variant = 3;
    break;
  default:
    return TC_SCP_UNSUPPORTED;
  }
  if (parameters->host_id.length)
    *variant |= 0x04;
  return TC_SCP_OK;
}

TC_SCP_result TC_SCP11_auth_command_data(TC_EC_curve curve,
                                         const TC_SCP11_auth_parameters* parameters,
                                         TC_bytes oce_ephemeral_public, TC_buffer output,
                                         size_t* written, size_t* crt_length)
{
  if (!scp11_auth_storage_valid(parameters, oce_ephemeral_public, output, written, crt_length))
    return TC_SCP_ARGUMENT;
  uint8_t variant;
  TC_SCP_result result = scp11_auth_variant(curve, parameters, oce_ephemeral_public, &variant);
  if (result != TC_SCP_OK)
    return result;

  const uint8_t fields[] = {0x90,
                            2,
                            0x11,
                            variant,
                            0x95,
                            1,
                            parameters->key_usage,
                            0x80,
                            1,
                            0x88,
                            0x81,
                            1,
                            parameters->key_length};
  const TC_bytes optional[] = {parameters->host_id, parameters->ca_klcc_id};
  static const uint8_t tags[] = {0x84, 0x42};
  /* Each identifier fits in 255 bytes. The CRT and point together fit even
   * on a 16-bit target. Size the command before writing any caller storage. */
  size_t content = sizeof fields;
  for (size_t i = 0; i < sizeof tags; ++i)
    if (optional[i].length)
      content += tc_tlv_header_size(1, optional[i].length) + optional[i].length;
  const size_t crt = tc_tlv_header_size(1, content) + content;
  const size_t total =
      crt + tc_tlv_header_size(2, oce_ephemeral_public.length) + oce_ephemeral_public.length;
  if (output.data) {
    if (output.capacity < total)
      return TC_SCP_LIMIT;
    uint8_t* next = tc_tlv_header_write(output.data, (const uint8_t[]){0xa6}, 1, content);
    memcpy(next, fields, sizeof fields);
    next += sizeof fields;
    for (size_t i = 0; i < sizeof tags; ++i) {
      if (!optional[i].length)
        continue;
      next = tc_tlv_header_write(next, &tags[i], 1, optional[i].length);
      memcpy(next, optional[i].data, optional[i].length);
      next += optional[i].length;
    }
    next += scp11_point_header(next, oce_ephemeral_public.length);
    memcpy(next, oce_ephemeral_public.data, oce_ephemeral_public.length);
  }
  *crt_length = crt;
  *written = total;
  return TC_SCP_OK;
}

#endif
