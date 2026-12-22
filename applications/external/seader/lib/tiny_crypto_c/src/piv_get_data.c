/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* GET DATA and the per-application framing of its answer (SP 800-73-5
 * Part 2 3.1.2, TWIC Part 2 v5 3.3.6 and 5.2). */
#include <tiny_crypto/piv_command.h>
#include "piv_link_internal.h"
#if TC_ENABLE_PIV_COMMAND && (TC_PIV_NEEDS_GET_DATA)
#include "internal.h"
#include "piv_container_internal.h"
#include "tlv_internal.h"
#include "twic_command_internal.h"

enum {
  GET_DATA = 0xcb,
  TAG_LIST = 0x5c,
  CONTAINER = 0x53,

  CONSTRUCTED = 0x20
};

/* 1 when tag is one complete ISO/IEC 7816-4 tag of 1 to 3 bytes. The TLV
 * header reader checks it followed by a zero length. */
static int tag_valid(TC_bytes tag)
{
  static const TC_TLV_limits limits = {TC_PIV_GET_DATA_TAG_BYTES + 1, 0, 1, 0};
  uint8_t header[TC_PIV_GET_DATA_TAG_BYTES + 1] = {0};
  TC_TLV_header parsed;
  if (!tag.data || !tag.length || tag.length > TC_PIV_GET_DATA_TAG_BYTES)
    return 0;
  memcpy(header, tag.data, tag.length);
  return tc_tlv_read_header((TC_bytes){header, tag.length + 1}, TC_TLV_ISO7816, &limits, &parsed) ==
             TC_TLV_OK &&
         parsed.tag_length == tag.length;
}

/* PIV answers: 7E and 7F61 return their own DO (Part 2 3.1.2), every other
 * tag a 53 container whose only empty form is 53 00 (Part 1 4.1.1). */
static TC_TLV_result piv_frame(TC_bytes data, TC_bytes tag, const TC_TLV_limits* limits,
                               TC_PIV_data_object* out)
{
  static const uint8_t discovery[] = {0x7e}, bit_group[] = {0x7f, 0x61};
  const int own_tag = (tag.length == 1 && tag.data[0] == discovery[0]) ||
                      (tag.length == 2 && !memcmp(tag.data, bit_group, 2));
  if (!own_tag) {
    TC_bytes contents;
    const TC_TLV_result result = tc_piv_container_contents(data, limits, &contents);
    if (result != TC_TLV_OK)
      return result;
    out->encoded = data;
    out->value = contents;
    out->form = TC_PIV_FORM_CONTAINER;
    return TC_TLV_OK;
  }
  TC_TLV_element element;
  const TC_TLV_result result = tc_tlv_read_definite(data, TC_TLV_ISO7816, limits, &element);
  if (result != TC_TLV_OK)
    return result;
  if (!tc_tlv_tag_matches(&element, tag) || element.encoded.length != data.length ||
      !element.value.length)
    return TC_TLV_INVALID;
  out->encoded = element.encoded;
  out->value = element.value;
  out->form = TC_PIV_FORM_TEMPLATE;
  return TC_TLV_OK;
}

/* Frame the answer data of a 9000 or 6282. */
TC_TLV_result tc_piv_object_frame(TC_PIV_application_id application, TC_bytes data, uint16_t sw,
                                  TC_bytes tag, TC_PIV_data_object* out)
{
  const TC_TLV_limits limits = {data.length, data.length, 1, 1};
  TC_TLV_result result;
#if TC_ENABLE_TWIC
  if (application == TC_PIV_APPLICATION_TWIC)
    result = tc_twic_object_frame(data, sw, tag, &limits, out);
  else
#else
  (void)application;
  (void)sw;
#endif
    /* PIV requires the 53 container, so an empty answer is malformed. */
    result = data.length ? piv_frame(data, tag, &limits, out) : TC_TLV_INVALID;
  /* The answer is complete, so a value past its end is malformed. */
  return result == TC_TLV_MORE ? TC_TLV_INVALID : result;
}

static TC_PIV_result data_prepare(TC_PIV_link* link, TC_bytes tag, TC_buffer response,
                                  TC_PIV_data_object* out, uint8_t* data, TC_APDU_command* command)
{
  if (!tc_piv_link_ready(link) || !out || !tag_valid(tag) ||
      !tc_piv_response_valid(link, response, out, sizeof *out) ||
      !tc_internal_ranges_disjoint(response.data, response.capacity, tag.data, tag.length))
    return TC_PIV_ARGUMENT;
  if (link->application == TC_PIV_APPLICATION_NONE) {
    TC_secure_zero(response.data, response.capacity);
    return TC_PIV_REFUSED;
  }
  /* Data field: 5C L tag (Part 2 Table 6). */
  static const uint8_t tag_list = TAG_LIST;
  uint8_t* end = tc_tlv_header_write(data, &tag_list, 1, tag.length);
  memcpy(end, tag.data, tag.length);
  *command = (TC_APDU_command){{data, (size_t)(end - data) + tag.length},
                               link->response_ne,
                               TC_PIV_PLAIN_CLA,
                               GET_DATA,
                               0x3f,
                               0xff};
  return TC_PIV_OK;
}

static TC_PIV_result data_finish(TC_PIV_link* link, TC_bytes tag, TC_buffer response,
                                 const TC_APDU_response* answer, TC_PIV_data_object* out)
{
  if (answer->sw != TC_PIV_SW_SUCCESS_VALUE && answer->sw != TC_PIV_SW_END_OF_OBJECT_VALUE)
    return tc_piv_link_fail(link, response, answer->sw, TC_PIV_CARD_STATUS);
  TC_PIV_data_object object;
  if (tc_piv_object_frame(link->application, answer->data, answer->sw, tag, &object) != TC_TLV_OK)
    return tc_piv_link_fail(link, response, 0, TC_PIV_INVALID);
  object.status = answer->sw;
  *out = object;
  return TC_PIV_OK;
}

TC_PIV_result tc_piv_get_data(TC_PIV_link* link, TC_bytes tag, TC_buffer response,
                              TC_PIV_data_object* out)
{
  uint8_t data[TC_PIV_GET_DATA_COMMAND_BYTES];
  TC_APDU_command command;
  TC_PIV_result result = data_prepare(link, tag, response, out, data, &command);
  if (result != TC_PIV_OK)
    return result;
  TC_APDU_response answer;
  result = tc_piv_link_transceive(link, TC_PIV_COMMAND_GET_DATA, &command, response, &answer);
  return result == TC_PIV_OK ? data_finish(link, tag, response, &answer, out) : result;
}

#if TC_APDU_ENABLE_CHANNEL
TC_PIV_result tc_piv_get_data_begin(TC_PIV_link* link, TC_bytes tag, TC_buffer response,
                                    TC_PIV_data_object* out, tc_piv_wire_command* wire,
                                    TC_buffer data, TC_APDU_exchange* exchange,
                                    TC_APDU_transmission* send)
{
  if (!data.data || data.capacity < TC_PIV_GET_DATA_COMMAND_BYTES)
    return TC_PIV_ARGUMENT;
  TC_APDU_command command;
  const TC_PIV_result prepared = data_prepare(link, tag, response, out, data.data, &command);
  if (prepared != TC_PIV_OK)
    return prepared;
  return tc_piv_link_exchange_begin(link, TC_PIV_COMMAND_GET_DATA, &command, response, wire,
                                    exchange, send);
}

TC_PIV_result tc_piv_get_data_finish(TC_PIV_link* link, TC_bytes tag, TC_buffer response,
                                     TC_PIV_data_object* out, const tc_piv_wire_command* wire,
                                     TC_APDU_result result, const TC_APDU_response* answer)
{
  TC_APDU_response clear = result == TC_APDU_OK ? *answer : (TC_APDU_response){0};
  const TC_PIV_result exchanged =
      tc_piv_link_exchange_complete(link, wire, response, result, &clear);
  return exchanged == TC_PIV_OK ? data_finish(link, tag, response, &clear, out) : exchanged;
}
#endif

#if TC_PIV_COMMAND_SELECTED(PIV_GET_DATA) || TC_PIV_COMMAND_SELECTED(TWIC_GET_DATA)
TC_PIV_result TC_PIV_get_data(TC_PIV_link* link, TC_bytes tag, TC_buffer response,
                              TC_PIV_data_object* out)
{
  if (tc_piv_link_ready(link) &&
      !tc_piv_public_application((TC_PIV_application_id)link->application,
                                 TC_PIV_CMD_OP_PIV_GET_DATA, TC_PIV_CMD_OP_TWIC_GET_DATA))
    return TC_PIV_UNSUPPORTED;
  return tc_piv_get_data(link, tag, response, out);
}
#endif
#endif
