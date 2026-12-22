/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* VERIFY: retry query and PIN submission (SP 800-73-5 Part 2 2.4.3,
 * 3.2.1 and 3.2.1.1). */
#include <tiny_crypto/piv_command.h>
#include "piv_link_internal.h"
#if TC_ENABLE_PIV_COMMAND && (TC_PIV_NEEDS_VERIFY_QUERY || TC_PIV_NEEDS_VERIFY_SUBMIT)
#include "internal.h"

enum {
  VERIFY = 0x20,
  REFERENCE_GLOBAL_PIN = 0x00,
  REFERENCE_PIN = 0x80,
  REFERENCE_OCC_FIRST = 0x96,
  REFERENCE_OCC_SECOND = 0x97,
  REFERENCE_PAIRING_CODE = 0x98,
  /* Part 2 2.4.3: 6 to 8 ASCII digits padded with FF to 8 bytes. */
  PIN_MIN_DIGITS = 6,
  PIN_BYTES = TC_PIV_VERIFY_PIN_BYTES,
  PIN_PADDING = 0xff,
  /* 63CX carries a 4-bit counter, and a floor below 2 would spend the last
   * try. */
  RETRIES_FLOOR = 2,
  RETRIES_MAXIMUM = 15,
  /* DO 99 (4), DO 8E (10) and SW1 SW2. */
  VERIFY_ANSWER_BYTES = TC_PIV_VERIFY_ANSWER_BYTES
};

#if TC_PIV_NEEDS_VERIFY_QUERY
static int pin_reference(uint8_t reference)
{
  return reference == REFERENCE_PIN || reference == REFERENCE_GLOBAL_PIN;
}
#endif

/* Refuse what the card must reject (Part 2 3.2.1): PIN references outside
 * the contact interface and the VCI, and the pairing code on contactless
 * without secure messaging. The PIN never crosses RF in plaintext (Part 1
 * Table 4). */
#if TC_PIV_NEEDS_VERIFY_QUERY
static TC_PIV_result verify_allowed(const TC_PIV_link* link, uint8_t reference)
{
  if (link->application == TC_PIV_APPLICATION_NONE)
    return TC_PIV_REFUSED;
  if (link->application != TC_PIV_APPLICATION_PIV)
    return TC_PIV_UNSUPPORTED;
  if (link->interface != TC_PIV_CONTACTLESS)
    return TC_PIV_OK;
  /* The VCI exists only on a secured link (Part 1 Table 2 footnote 9). */
  if (pin_reference(reference))
    return (link->flags & TC_PIV_LINK_VCI) && (link->flags & TC_PIV_LINK_SECURED) ? TC_PIV_OK
                                                                                  : TC_PIV_REFUSED;
  return link->flags & TC_PIV_LINK_SECURED ? TC_PIV_OK : TC_PIV_REFUSED;
}
#endif

static TC_APDU_command verify_command(uint8_t reference, TC_bytes data)
{
  return (TC_APDU_command){data, 0, TC_PIV_PLAIN_CLA, VERIFY, 0x00, reference};
}

static TC_PIV_result verify_answer(TC_PIV_link* link, TC_buffer buffer,
                                   const TC_APDU_response* answer)
{
  /* VERIFY answers carry no data (Part 2 3.2.1). */
  return answer->data.length ? tc_piv_link_fail(link, buffer, 0, TC_PIV_INVALID) : TC_PIV_OK;
}

/* Send one VERIFY with P1 00 and no Le. The answer carries SW1 SW2, and
 * under secure messaging 99 02 SW 8E 08 MAC before them (Part 2 4.2.6). */
static TC_PIV_result verify_send(TC_PIV_link* link, uint8_t reference, TC_bytes data, uint16_t* sw)
{
  uint8_t answer_bytes[VERIFY_ANSWER_BYTES];
  const TC_APDU_command command = verify_command(reference, data);
  TC_APDU_response answer;
  const TC_buffer buffer = {answer_bytes, sizeof answer_bytes};
  const TC_PIV_result result =
      tc_piv_link_transceive(link, TC_PIV_COMMAND_VERIFY, &command, buffer, &answer);
  if (result != TC_PIV_OK)
    return result;
  const TC_PIV_result checked = verify_answer(link, buffer, &answer);
  if (checked == TC_PIV_OK)
    *sw = answer.sw;
  return checked;
}

/* Record the card's answer for a PIN reference: only 9000 means its
 * security status is TRUE (Part 2 3.2.1.1). The link keeps one PIN flag for
 * 80 and 00, so a negative answer for either clears it. */
#if TC_PIV_NEEDS_VERIFY_QUERY
static void pin_status_record(TC_PIV_link* link, uint8_t reference, uint16_t sw)
{
  if (!pin_reference(reference))
    return;
  if (sw == TC_PIV_SW_SUCCESS_VALUE)
    link->flags |= TC_PIV_LINK_PIN_VERIFIED;
  else
    link->flags &= (uint8_t)~TC_PIV_LINK_PIN_VERIFIED;
}
#endif

/* Interpret a retry query with TC_PIV_status_classify: 9000 verified, 63CX
 * with a count, 6300 without one (Part 2 footnote 7). Other statuses are
 * CARD_STATUS. The classifier writes retries only for 63CX. */
#if TC_PIV_NEEDS_VERIFY_QUERY
static TC_PIV_result query_result(TC_PIV_link* link, uint8_t reference, uint16_t sw,
                                  TC_PIV_reference_status* status)
{
  unsigned retries = RETRIES_MAXIMUM + 1u;
  const TC_PIV_status meaning =
      tc_piv_status_classify(sw, TC_PIV_COMMAND_VERIFY, link->application, &retries);
  pin_status_record(link, reference, sw);
  if (meaning != TC_PIV_SW_SUCCESS && meaning != TC_PIV_SW_VERIFY_FAILED)
    return TC_PIV_CARD_STATUS;
  status->retries = 0;
  status->verified = 0;
  status->submitted = 0;
  status->retries_known = 0;
  if (meaning == TC_PIV_SW_SUCCESS) {
    status->verified = 1;
    return TC_PIV_OK;
  }
  if (retries <= RETRIES_MAXIMUM) {
    status->retries = retries;
    status->retries_known = 1;
  }
  return TC_PIV_OK;
}
#endif

#if TC_PIV_COMMAND_SELECTED(VERIFY_STATUS) || TC_PIV_COMMAND_SELECTED(PIN_VERIFY)
static TC_PIV_result query_check(TC_PIV_link* link, uint8_t reference, TC_PIV_reference_status* out)
{
  if (!tc_piv_link_ready(link) || !out)
    return TC_PIV_ARGUMENT;
  if (reference == REFERENCE_OCC_FIRST || reference == REFERENCE_OCC_SECOND)
    return TC_PIV_UNSUPPORTED;
  if (!pin_reference(reference) && reference != REFERENCE_PAIRING_CODE)
    return TC_PIV_ARGUMENT;
  return verify_allowed(link, reference);
}
#endif

#if TC_PIV_COMMAND_SELECTED(VERIFY_STATUS)
TC_PIV_result tc_piv_verify_status(TC_PIV_link* link, uint8_t reference,
                                   TC_PIV_reference_status* out)
{
  TC_PIV_result result = query_check(link, reference, out);
  if (result != TC_PIV_OK)
    return result;
  uint16_t sw = 0;
  result = verify_send(link, reference, (TC_bytes){NULL, 0}, &sw);
  if (result != TC_PIV_OK)
    return result;
  TC_PIV_reference_status status;
  result = query_result(link, reference, sw, &status);
  if (result == TC_PIV_OK)
    *out = status;
  return result;
}
#endif

#if TC_PIV_NEEDS_VERIFY_SUBMIT
int tc_piv_digits_valid(TC_bytes digits, size_t minimum)
{
  if (!digits.data || digits.length < minimum || digits.length > PIN_BYTES)
    return 0;
  for (size_t i = 0; i < digits.length; ++i)
    if (digits.data[i] < '0' || digits.data[i] > '9')
      return 0;
  return 1;
}
#endif

#if TC_PIV_NEEDS_VERIFY_SUBMIT
void tc_piv_pin_pad(TC_bytes digits, uint8_t* padded)
{
  memset(padded, PIN_PADDING, PIN_BYTES);
  memcpy(padded, digits.data, digits.length);
}

TC_PIV_result tc_piv_verify_submit(TC_PIV_link* link, uint8_t reference, TC_bytes digits,
                                   uint16_t* sw)
{
  uint8_t padded[PIN_BYTES];
  tc_piv_pin_pad(digits, padded);
  const TC_PIV_result result = verify_send(link, reference, (TC_bytes){padded, sizeof padded}, sw);
  TC_secure_zero(padded, sizeof padded);
  return result;
}
#endif

/* Submit the padded PIN once. No retry and no length correction. */
#if TC_PIV_COMMAND_SELECTED(PIN_VERIFY)
static TC_PIV_result submitted_result(TC_PIV_link* link, uint8_t reference, uint16_t sw,
                                      TC_PIV_reference_status* status)
{
  pin_status_record(link, reference, sw);
  if (sw != TC_PIV_SW_SUCCESS_VALUE)
    return TC_PIV_CARD_STATUS;
  /* Success resets the counter to an unreported value. */
  status->retries = 0;
  status->retries_known = 0;
  status->verified = 1;
  status->submitted = 1;
  return TC_PIV_OK;
}
#endif

#if TC_PIV_COMMAND_SELECTED(PIN_VERIFY)
TC_PIV_result tc_piv_pin_check(TC_PIV_link* link, uint8_t reference, TC_bytes pin,
                               unsigned minimum_retries, TC_PIV_reference_status* out)
{
  if (!tc_piv_link_ready(link) || !out || !pin_reference(reference) ||
      !tc_piv_digits_valid(pin, PIN_MIN_DIGITS) || minimum_retries < RETRIES_FLOOR ||
      minimum_retries > RETRIES_MAXIMUM || !tc_piv_link_disjoint(link, pin.data, pin.length) ||
      !tc_internal_ranges_disjoint(pin.data, pin.length, out, sizeof *out))
    return TC_PIV_ARGUMENT;
  return verify_allowed(link, reference);
}

TC_PIV_result tc_piv_pin_retry_check(const TC_PIV_reference_status* status, unsigned minimum)
{
  /* A card without a count gives no basis for enforcing the retry floor. */
  return status->retries_known && status->retries >= minimum ? TC_PIV_OK : TC_PIV_REFUSED;
}

TC_PIV_result tc_piv_pin_verify(TC_PIV_link* link, uint8_t reference, TC_bytes pin,
                                unsigned minimum_retries, TC_PIV_reference_status* out)
{
  TC_PIV_result result = tc_piv_pin_check(link, reference, pin, minimum_retries, out);
  if (result != TC_PIV_OK)
    return result;
  uint16_t sw = 0;
  result = verify_send(link, reference, (TC_bytes){NULL, 0}, &sw);
  if (result != TC_PIV_OK)
    return result;
  TC_PIV_reference_status status;
  result = query_result(link, reference, sw, &status);
  if (result != TC_PIV_OK)
    return result;
  if (!status.verified) {
    result = tc_piv_pin_retry_check(&status, minimum_retries);
    if (result != TC_PIV_OK)
      return result;
    result = tc_piv_verify_submit(link, reference, pin, &sw);
    if (result != TC_PIV_OK)
      return result;
    result = submitted_result(link, reference, sw, &status);
    if (result != TC_PIV_OK)
      return result;
  }
  *out = status;
  return TC_PIV_OK;
}
#endif

#if TC_APDU_ENABLE_CHANNEL
TC_PIV_result tc_piv_verify_exchange_begin(TC_PIV_link* link, uint8_t reference, TC_bytes data,
                                           TC_buffer response, tc_piv_wire_command* wire,
                                           TC_APDU_exchange* exchange, TC_APDU_transmission* send)
{
  const TC_APDU_command command = verify_command(reference, data);
  return tc_piv_link_exchange_begin(link, TC_PIV_COMMAND_VERIFY, &command, response, wire, exchange,
                                    send);
}

TC_PIV_result tc_piv_verify_exchange_finish(TC_PIV_link* link, TC_buffer response,
                                            const tc_piv_wire_command* wire, TC_APDU_result result,
                                            const TC_APDU_response* answer, uint16_t* sw)
{
  TC_APDU_response clear = result == TC_APDU_OK ? *answer : (TC_APDU_response){0};
  TC_PIV_result checked = tc_piv_link_exchange_complete(link, wire, response, result, &clear);
  if (checked == TC_PIV_OK)
    checked = verify_answer(link, response, &clear);
  if (checked == TC_PIV_OK)
    *sw = clear.sw;
  return checked;
}
#endif

#if TC_APDU_ENABLE_CHANNEL &&                                                                      \
    (TC_PIV_COMMAND_SELECTED(VERIFY_STATUS) || TC_PIV_COMMAND_SELECTED(PIN_VERIFY))
TC_PIV_result tc_piv_verify_begin(TC_PIV_link* link, uint8_t reference, TC_bytes data,
                                  TC_buffer response, TC_PIV_reference_status* out,
                                  tc_piv_wire_command* wire, TC_APDU_exchange* exchange,
                                  TC_APDU_transmission* send)
{
  const TC_PIV_result checked = query_check(link, reference, out);
  if (checked != TC_PIV_OK)
    return checked;
  return tc_piv_verify_exchange_begin(link, reference, data, response, wire, exchange, send);
}

TC_PIV_result tc_piv_verify_finish(TC_PIV_link* link, uint8_t reference, TC_buffer response,
                                   TC_PIV_reference_status* out, const tc_piv_wire_command* wire,
                                   TC_APDU_result result, const TC_APDU_response* answer,
                                   int submitted)
{
  uint16_t sw = 0;
  const TC_PIV_result checked =
      tc_piv_verify_exchange_finish(link, response, wire, result, answer, &sw);
  if (checked != TC_PIV_OK)
    return checked;
#if TC_PIV_COMMAND_SELECTED(PIN_VERIFY)
  if (submitted)
    return submitted_result(link, reference, sw, out);
#else
  (void)submitted;
#endif
  return query_result(link, reference, sw, out);
}
#endif

#if TC_PIV_COMMAND_SELECTED(VERIFY_STATUS)
TC_PIV_result TC_PIV_verify_status(TC_PIV_link* link, uint8_t reference,
                                   TC_PIV_reference_status* out)
{
  return tc_piv_verify_status(link, reference, out);
}
#endif

#if TC_PIV_COMMAND_SELECTED(PIN_VERIFY)
TC_PIV_result TC_PIV_pin_verify(TC_PIV_link* link, uint8_t reference, TC_bytes pin,
                                unsigned minimum_retries, TC_PIV_reference_status* out)
{
  return tc_piv_pin_verify(link, reference, pin, minimum_retries, out);
}
#endif
#endif
