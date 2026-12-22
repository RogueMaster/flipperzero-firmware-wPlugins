/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* SELECT and the application property template reader. */
#include <tiny_crypto/piv_command.h>
#include "apdu_internal.h"
#include "piv_link_internal.h"
#if TC_ENABLE_PIV_COMMAND && (TC_PIV_NEEDS_APPLICATION)
#include "internal.h"
#include "tlv_internal.h"
#include "twic_aid_internal.h"

enum {
  SELECT = 0xa4,
  SELECT_BY_NAME = 0x04,
  TEMPLATE = 0x61,          /* application property template */
  AID = 0x4f,               /* application identifier */
  AUTHORITY = 0x79,         /* coexistent tag allocation authority */
  LABEL = 0x50,             /* application label */
  ALGORITHMS = 0xac,        /* cryptographic algorithm identifier template */
  ALGORITHM = 0x80,         /* one algorithm identifier */
  OBJECT_IDENTIFIER = 0x06, /* object identifier, value 00 */
  INTEGER = 0x02,
  URL = 0x5f50,    /* uniform resource locator */
  LIMITS = 0x7f66, /* extended length information (ISO/IEC 7816-4 12.8.1) */
  SUITE_CS2 = 0x27,
  SUITE_CS7 = 0x2e,
  /* ISO/IEC 7816-4 12.8.1 limits the channel can apply: a header, and SW1
   * SW2 with one byte. */
  MIN_COMMAND_BYTES = TC_APDU_HEADER_BYTES,
  MIN_RESPONSE_BYTES = TC_APDU_STATUS_BYTES + 1
};

const uint8_t* tc_piv_aid_prefix(TC_PIV_application_id application)
{
  if (application == TC_PIV_APPLICATION_PIV)
    return tc_piv_aid;
#if TC_ENABLE_TWIC
  if (application == TC_PIV_APPLICATION_TWIC)
    return tc_twic_aid_prefix;
#endif
  return NULL;
}

/* Fixed framing bounds of the template (documented in piv_command.h). */
static const TC_TLV_limits template_limits = {4096, 4096, 64, 4};

/* Keep the value of a DO that may appear once. seen collects one bit per DO,
 * and a second occurrence is INVALID. */
static TC_TLV_result keep_once(TC_bytes* slot, unsigned* seen, unsigned bit,
                               const TC_TLV_element* element)
{
  if (*seen & bit)
    return TC_TLV_INVALID;
  *seen |= bit;
  *slot = element->value;
  return TC_TLV_OK;
}

/* Read a 7F66 size limit: a nonzero unsigned big-endian count. ISO/IEC
 * 7816-4 12.8.1 asks for a positive INTEGER, and TWIC NEXGEN cards send 32769
 * as 80 01 without the leading 00 of two's complement, so a set top bit is a
 * size. A leading 00 is accepted only before such a byte. Values above
 * SIZE_MAX read as SIZE_MAX. */
static TC_TLV_result size_limit(TC_bytes value, size_t* out)
{
  if (!value.length || (value.length > 1 && !value.data[0] && !(value.data[1] & 0x80)))
    return TC_TLV_INVALID;
  size_t result = 0;
  for (size_t i = 0; i < value.length; ++i)
    result = result > (SIZE_MAX >> 8) ? SIZE_MAX : (result << 8) | value.data[i];
  if (!result)
    return TC_TLV_INVALID;
  *out = result;
  return TC_TLV_OK;
}

/* DO 7F66: exactly two 02 size limits, command and response APDU bytes. */
static TC_TLV_result limits_read(const TC_TLV_reader* parent, const TC_TLV_element* element,
                                 TC_PIV_application* out)
{
  TC_TLV_reader reader;
  TC_TLV_element integer;
  size_t values[2] = {0, 0};
  TC_TLV_result result = tc_tlv_reader_child(&reader, parent, element);
  for (size_t i = 0; result == TC_TLV_OK && i < 2; ++i) {
    result = tc_tlv_next(&reader, &integer);
    if (result == TC_TLV_OK)
      result =
          tc_tlv_tag_is(&integer, INTEGER) ? size_limit(integer.value, &values[i]) : TC_TLV_INVALID;
  }
  if (result == TC_TLV_OK && tc_tlv_next(&reader, &integer) != TC_TLV_END)
    result = TC_TLV_INVALID;
  if (result != TC_TLV_OK)
    return result == TC_TLV_END ? TC_TLV_INVALID : result;
  if (values[0] < MIN_COMMAND_BYTES || values[1] < MIN_RESPONSE_BYTES)
    return TC_TLV_INVALID;
  out->max_command_bytes = values[0];
  out->max_response_bytes = values[1];
  return TC_TLV_OK;
}

/* AC (SP 800-73-5 Part 2 Table 5): one-byte 80 algorithm identifiers, at
 * least one, exactly one 06 01 00, and at most one of the SM suites 27 and 2E
 * (Part 2 3.1.1). */
static TC_TLV_result algorithms_read(const TC_TLV_reader* parent, const TC_TLV_element* element,
                                     uint8_t* suite)
{
  TC_TLV_reader reader;
  TC_TLV_element child;
  size_t algorithms = 0, identifiers = 0;
  uint8_t found = 0;
  TC_TLV_result result = tc_tlv_reader_child(&reader, parent, element);
  while (result == TC_TLV_OK && (result = tc_tlv_next(&reader, &child)) == TC_TLV_OK) {
    if (tc_tlv_tag_is(&child, ALGORITHM)) {
      if (child.value.length != 1)
        return TC_TLV_INVALID;
      ++algorithms;
      const uint8_t algorithm = child.value.data[0];
      if (algorithm == SUITE_CS2 || algorithm == SUITE_CS7) {
        if (found)
          return TC_TLV_INVALID;
        found = algorithm;
      }
    } else if (tc_tlv_tag_is(&child, OBJECT_IDENTIFIER)) {
      if (child.value.length != 1 || child.value.data[0] || ++identifiers > 1)
        return TC_TLV_INVALID;
    }
  }
  if (result != TC_TLV_END)
    return result;
  if (!algorithms || identifiers != 1)
    return TC_TLV_INVALID;
  *suite = found;
  return TC_TLV_OK;
}

/* 79 (Part 2 Table 4) holds one nonempty 4F. */
static TC_TLV_result authority_read(const TC_TLV_reader* parent, const TC_TLV_element* element)
{
  TC_TLV_reader reader;
  TC_TLV_element child;
  TC_bytes rid = {NULL, 0};
  unsigned seen = 0;
  TC_TLV_result result = tc_tlv_reader_child(&reader, parent, element);
  while (result == TC_TLV_OK && (result = tc_tlv_next(&reader, &child)) == TC_TLV_OK)
    if (tc_tlv_tag_is(&child, AID) && (result = keep_once(&rid, &seen, 1u, &child)) != TC_TLV_OK)
      return result;
  if (result != TC_TLV_END)
    return result;
  return rid.length ? TC_TLV_OK : TC_TLV_INVALID;
}

/* The DOs of one 61 template. seen holds one bit per FIELD_* DO. */
enum {
  FIELD_AID = 1u << 0,
  FIELD_AUTHORITY = 1u << 1,
  FIELD_LABEL = 1u << 2,
  FIELD_URL = 1u << 3,
  FIELD_ALGORITHMS = 1u << 4,
  FIELD_LIMITS = 1u << 5
};
typedef struct {
  TC_bytes aid, authority, label, url, algorithms;
  unsigned seen;
  uint8_t suite;
} template_fields;

static TC_TLV_result template_read(const TC_TLV_reader* parent, const TC_TLV_element* element,
                                   template_fields* fields)
{
  TC_TLV_reader reader;
  TC_TLV_element child;
  TC_TLV_result result = tc_tlv_reader_child(&reader, parent, element);
  while (result == TC_TLV_OK && (result = tc_tlv_next(&reader, &child)) == TC_TLV_OK) {
    if (tc_tlv_tag_is(&child, AID))
      result = keep_once(&fields->aid, &fields->seen, FIELD_AID, &child);
    else if (tc_tlv_tag_is(&child, AUTHORITY)) {
      result = keep_once(&fields->authority, &fields->seen, FIELD_AUTHORITY, &child);
      if (result == TC_TLV_OK)
        result = authority_read(&reader, &child);
    } else if (tc_tlv_tag_is(&child, LABEL))
      result = keep_once(&fields->label, &fields->seen, FIELD_LABEL, &child);
    else if (tc_tlv_tag_is(&child, URL))
      result = keep_once(&fields->url, &fields->seen, FIELD_URL, &child);
    else if (tc_tlv_tag_is(&child, ALGORITHMS)) {
      result = keep_once(&fields->algorithms, &fields->seen, FIELD_ALGORITHMS, &child);
      if (result == TC_TLV_OK)
        result = algorithms_read(&reader, &child, &fields->suite);
    }
  }
  if (result != TC_TLV_END)
    return result;
  return (fields->seen & (FIELD_AID | FIELD_AUTHORITY)) == (FIELD_AID | FIELD_AUTHORITY)
             ? TC_TLV_OK
             : TC_TLV_INVALID;
}

/* Profile from the version bytes (SP 800-73-5 Part 1 2.2, TWIC Part 2 v11 section 4). */
static TC_TLV_result profile_get(const uint8_t* version, TC_PIV_application_id expected,
                                 unsigned flags, TC_PIV_card_profile* out)
{
  if (version[0] != TC_PIV_AID_VERSION)
    return TC_TLV_UNSUPPORTED;
#if TC_ENABLE_TWIC
  if (expected == TC_PIV_APPLICATION_TWIC)
    return tc_twic_aid_profile(version[1], flags, out);
#endif
  (void)expected;
  (void)flags;
  if (version[1])
    return TC_TLV_UNSUPPORTED;
  *out = TC_PIV_CARD;
  return TC_TLV_OK;
}

static TC_TLV_result application_parse(TC_bytes response, TC_PIV_application_id expected,
                                       unsigned flags, TC_PIV_application* out)
{
  TC_TLV_frame frames[4];
  TC_TLV_result result =
      tc_tlv_walk(response, TC_TLV_ISO7816, &template_limits,
                  (TC_TLV_frames){frames, sizeof frames / sizeof *frames}, NULL, NULL);
  TC_TLV_reader reader = {0};
  TC_TLV_element element;
  if (result == TC_TLV_OK)
    result = tc_tlv_reader_init(&reader, response, TC_TLV_ISO7816, &template_limits);
  if (result != TC_TLV_OK)
    return result;
  template_fields fields;
  memset(&fields, 0, sizeof fields);
  TC_PIV_application parsed;
  memset(&parsed, 0, sizeof parsed);
  size_t index = 0;
  while ((result = tc_tlv_next(&reader, &element)) == TC_TLV_OK) {
    if (tc_tlv_tag_is(&element, TEMPLATE)) {
      result = index ? TC_TLV_INVALID : template_read(&reader, &element, &fields);
    } else if (!index) {
      result = TC_TLV_INVALID;
    } else if (tc_tlv_tag_is(&element, LIMITS)) {
      if (fields.seen & FIELD_LIMITS)
        result = TC_TLV_INVALID;
      fields.seen |= FIELD_LIMITS;
      if (result == TC_TLV_OK)
        result = limits_read(&reader, &element, &parsed);
    }
    if (result != TC_TLV_OK)
      return result;
    ++index;
  }
  if (result != TC_TLV_END)
    return result;
  if (!index)
    return TC_TLV_INVALID;
  const uint8_t* prefix = tc_piv_aid_prefix(expected);
  if (fields.aid.length != TC_PIV_AID_BYTES ||
      memcmp(fields.aid.data, prefix, TC_PIV_AID_PREFIX_BYTES) != 0)
    return TC_TLV_INVALID;
  const uint8_t* version = fields.aid.data + TC_PIV_AID_PREFIX_BYTES;
  result = profile_get(version, expected, flags, &parsed.profile);
  if (result != TC_TLV_OK)
    return result;
  parsed.aid = fields.aid;
  parsed.label = fields.label;
  parsed.url = fields.url;
  parsed.algorithms = fields.algorithms;
  parsed.version[0] = version[0];
  parsed.version[1] = version[1];
  parsed.sm_suite = fields.suite;
  *out = parsed;
  return TC_TLV_OK;
}

TC_TLV_result tc_piv_application_read(TC_bytes response, TC_PIV_application_id expected,
                                      unsigned flags, TC_PIV_application* out)
{
  if (!out || !tc_internal_span_valid(response.data, response.length) ||
      !tc_piv_aid_prefix(expected) ||
      (flags & ~(unsigned)TC_PIV_SELECT_TWIC_SUBVERSION_COMPATIBLE) ||
      !tc_internal_ranges_disjoint(response.data, response.length, out, sizeof *out))
    return TC_TLV_ARGUMENT;
  const TC_TLV_result result = application_parse(response, expected, flags, out);
  /* A template cut short is malformed: the response is complete. */
  return result == TC_TLV_MORE ? TC_TLV_INVALID : result;
}

#if TC_PIV_NEEDS_SELECT
static TC_PIV_result template_result(TC_TLV_result result)
{
  switch (result) {
  case TC_TLV_LIMIT:
    return TC_PIV_LIMIT;
  case TC_TLV_UNSUPPORTED:
    return TC_PIV_UNSUPPORTED;
  default:
    return TC_PIV_INVALID;
  }
}

/* The card changed or may have changed its selection to another
 * application: clear the application and its security statuses (SP 800-73-5
 * Part 2 2.4.2 and 3.1.1). Secure messaging belongs to the PIV application
 * (Part 2 4), so the session ends too. */
static void selection_reset(TC_PIV_link* link)
{
  tc_piv_link_unbind(link);
  link->application = TC_PIV_APPLICATION_NONE;
  link->profile = TC_PIV_CARD;
  link->sm_suite = 0;
  link->flags &= (uint8_t)~(TC_PIV_LINK_VCI | TC_PIV_LINK_PIN_VERIFIED);
}

/* Record the selected application and apply its card limits and GET
 * RESPONSE flags. */
static TC_PIV_result selection_apply(TC_PIV_link* link, TC_PIV_application_id application,
                                     const TC_PIV_application* selected)
{
  const TC_APDU_result result =
      tc_apdu_channel_restrict(&link->channel, selected->max_command_bytes,
                               selected->max_response_bytes, TC_APDU_GET_RESPONSE_PLAIN_CLA);
  if (result != TC_APDU_OK)
    return result == TC_APDU_ERROR ? TC_PIV_ERROR : TC_PIV_INVALID;
  link->application = (uint8_t)application;
  link->profile = (uint8_t)selected->profile;
  link->sm_suite = selected->sm_suite;
  return TC_PIV_OK;
}

static TC_PIV_result selection_prepare(TC_PIV_link* link, TC_PIV_application_id application,
                                       unsigned flags, TC_buffer response, TC_PIV_application* out,
                                       TC_APDU_command* command)
{
  const uint8_t* prefix = tc_piv_aid_prefix(application);
  if (!tc_piv_link_ready(link) || !out || !prefix ||
      (flags & ~(unsigned)TC_PIV_SELECT_TWIC_SUBVERSION_COMPATIBLE) ||
      !tc_piv_response_valid(link, response, out, sizeof *out))
    return TC_PIV_ARGUMENT;
  /* PIV selects by the complete AID, TWIC by the 9-byte prefix (TWIC Part 2
   * v5 5.1, TWIC Part 3 v4 D.3). SELECT is never protected (Part 2 4.2). */
  const TC_bytes aid = application == TC_PIV_APPLICATION_PIV
                           ? (TC_bytes){tc_piv_aid, TC_PIV_AID_BYTES}
                           : (TC_bytes){prefix, TC_PIV_AID_PREFIX_BYTES};
  *command =
      (TC_APDU_command){aid, TC_APDU_SHORT_MAX_NE, TC_PIV_PLAIN_CLA, SELECT, SELECT_BY_NAME, 0x00};
  return TC_PIV_OK;
}

static TC_PIV_result selection_finish(TC_PIV_link* link, TC_PIV_application_id application,
                                      unsigned flags, TC_buffer response, TC_PIV_application* out,
                                      TC_PIV_result result, const TC_APDU_response* answer)
{
  /* Reselecting the current application keeps its state whatever the
   * outcome. A failed SELECT keeps the current application and its security
   * statuses (Part 2 3.1.1). A 9000, or a transport failure with an unknown
   * outcome, moves the card away from the current application. */
  const int switching = link->application != (uint8_t)application;
  if (switching && (result != TC_PIV_OK || answer->sw == TC_PIV_SW_SUCCESS_VALUE))
    selection_reset(link);
  if (result != TC_PIV_OK)
    return result;
  if (answer->sw != TC_PIV_SW_SUCCESS_VALUE)
    return tc_piv_link_fail(link, response, answer->sw, TC_PIV_CARD_STATUS);
  TC_PIV_application selected;
  const TC_TLV_result read = tc_piv_application_read(answer->data, application, flags, &selected);
  if (read != TC_TLV_OK)
    return tc_piv_link_fail(link, response, 0, template_result(read));
  result = selection_apply(link, application, &selected);
  if (result != TC_PIV_OK)
    return tc_piv_link_fail(link, response, 0, result);
  *out = selected;
  return TC_PIV_OK;
}

TC_PIV_result tc_piv_select(TC_PIV_link* link, TC_PIV_application_id application, unsigned flags,
                            TC_buffer response, TC_PIV_application* out)
{
  TC_APDU_command command;
  TC_PIV_result result = selection_prepare(link, application, flags, response, out, &command);
  if (result != TC_PIV_OK)
    return result;
  TC_APDU_response answer;
  result = tc_piv_link_transceive(link, TC_PIV_COMMAND_SELECT, &command, response, &answer);
  return selection_finish(link, application, flags, response, out, result, &answer);
}

#if TC_APDU_ENABLE_CHANNEL
TC_PIV_result tc_piv_select_begin(TC_PIV_link* link, TC_PIV_application_id application,
                                  unsigned flags, TC_buffer response, TC_PIV_application* out,
                                  TC_APDU_exchange* exchange, TC_APDU_transmission* send)
{
  TC_APDU_command command;
  const TC_PIV_result result = selection_prepare(link, application, flags, response, out, &command);
  if (result != TC_PIV_OK)
    return result;
  link->command = TC_PIV_COMMAND_SELECT;
  link->status = 0;
  const TC_APDU_result started =
      TC_APDU_exchange_begin(&link->channel, exchange, &command, response, 0, send);
  if (started == TC_APDU_OK)
    return TC_PIV_OK;
  return tc_piv_select_finish(link, application, flags, response, out, started, NULL);
}

TC_PIV_result tc_piv_select_finish(TC_PIV_link* link, TC_PIV_application_id application,
                                   unsigned flags, TC_buffer response, TC_PIV_application* out,
                                   TC_APDU_result result, const TC_APDU_response* answer)
{
  const TC_PIV_result exchanged =
      tc_piv_link_exchange_finish(link, response, answer, tc_piv_channel_result(result));
  return selection_finish(link, application, flags, response, out, exchanged, answer);
}
#endif

#endif

#if TC_PIV_COMMAND_SELECTED(PIV_APPLICATION) || TC_PIV_COMMAND_SELECTED(TWIC_APPLICATION)
TC_TLV_result TC_PIV_application_read(TC_bytes response, TC_PIV_application_id expected,
                                      unsigned flags, TC_PIV_application* out)
{
  if (!tc_piv_public_application(expected, TC_PIV_CMD_OP_PIV_APPLICATION,
                                 TC_PIV_CMD_OP_TWIC_APPLICATION))
    return TC_TLV_UNSUPPORTED;
  return tc_piv_application_read(response, expected, flags, out);
}
#endif

#if TC_PIV_COMMAND_SELECTED(PIV_SELECT) || TC_PIV_COMMAND_SELECTED(TWIC_SELECT)
TC_PIV_result TC_PIV_select(TC_PIV_link* link, TC_PIV_application_id application, unsigned flags,
                            TC_buffer response, TC_PIV_application* out)
{
  if (!tc_piv_public_application(application, TC_PIV_CMD_OP_PIV_SELECT, TC_PIV_CMD_OP_TWIC_SELECT))
    return TC_PIV_UNSUPPORTED;
  return tc_piv_select(link, application, flags, response, out);
}
#endif
#endif
