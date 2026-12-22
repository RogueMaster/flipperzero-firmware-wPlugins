/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* Link lifecycle, state and the command dispatch of the PIV card commands. */
#include <tiny_crypto/piv_command.h>
#include "apdu_internal.h"
#if TC_PIV_COMMAND_NEEDS_LINK
#include "internal.h"
#include "piv_link_internal.h"
#if TC_ENABLE_PIV_SM_APDU
#include <tiny_crypto/piv_sm.h>
#endif

/* Smallest command scratch for format: every SHORT fragment, or the largest
 * EXTENDED command of this module within the card limit. */
static size_t scratch_minimum(const TC_APDU_channel_options* options)
{
  if (options->format == TC_APDU_SHORT)
    return TC_APDU_SHORT_COMMAND_MAX_BYTES;
  const size_t largest = TC_PIV_EXTENDED_SCRATCH_BYTES;
  return options->max_command_bytes && options->max_command_bytes < largest
             ? options->max_command_bytes
             : largest;
}

/* 0 selects Le 00. SHORT allows up to 256 and EXTENDED up to 65536
 * (ISO/IEC 7816-4 5.2). */
static int response_ne_valid(const TC_PIV_link_options* options)
{
  const uint32_t maximum =
      options->channel.format == TC_APDU_EXTENDED ? TC_APDU_MAX_NE : TC_APDU_SHORT_MAX_NE;
  return options->response_ne <= maximum;
}

TC_PIV_result TC_PIV_link_init(TC_PIV_link* link, TC_APDU_transport transport,
                               const TC_PIV_link_options* options, TC_buffer command_scratch)
{
  if (!link || !options || !command_scratch.data ||
      (options->interface != TC_PIV_CONTACT && options->interface != TC_PIV_CONTACTLESS) ||
      (options->channel.format != TC_APDU_SHORT && options->channel.format != TC_APDU_EXTENDED) ||
      !response_ne_valid(options) ||
      command_scratch.capacity < scratch_minimum(&options->channel) ||
      !tc_internal_ranges_disjoint(command_scratch.data, command_scratch.capacity, link,
                                   sizeof *link) ||
      !tc_internal_ranges_disjoint(command_scratch.data, command_scratch.capacity, options,
                                   sizeof *options))
    return TC_PIV_ARGUMENT;
  /* The channel checks the remaining options and writes only on success. */
  if (tc_apdu_channel_init(&link->channel, transport, &options->channel, command_scratch) !=
      TC_APDU_OK)
    return TC_PIV_ARGUMENT;
  link->security = NULL;
  link->sm = NULL;
  link->sm_workspace = NULL;
  link->sm_scratch = NULL;
  link->sm_scratch_capacity = 0;
  link->response_ne = options->response_ne ? options->response_ne : TC_APDU_SHORT_MAX_NE;
  link->status = 0;
  link->interface = (uint8_t)options->interface;
  link->application = TC_PIV_APPLICATION_NONE;
  link->profile = TC_PIV_CARD;
  link->command = TC_PIV_COMMAND_SELECT;
  link->sm_suite = 0;
  link->flags = 0;
  return TC_PIV_OK;
}

void tc_piv_link_info_get(const TC_PIV_link* link, TC_PIV_link_info* out)
{
  if (!link || !out)
    return;
  out->interface = (TC_PIV_interface)link->interface;
  out->application = (TC_PIV_application_id)link->application;
  out->profile = (TC_PIV_card_profile)link->profile;
  out->secured = (link->flags & TC_PIV_LINK_SECURED) != 0;
  out->sm_lost = (link->flags & TC_PIV_LINK_SM_LOST) != 0;
  out->vci = (link->flags & TC_PIV_LINK_VCI) != 0;
  out->pin_verified = (link->flags & TC_PIV_LINK_PIN_VERIFIED) != 0;
  out->sm_suite = link->sm_suite;
}

uint16_t tc_piv_link_status(const TC_PIV_link* link)
{
  return link ? link->status : 0;
}

void tc_piv_link_unbind(TC_PIV_link* link)
{
#if TC_ENABLE_PIV_SM_APDU
  if (link->security)
    link->security->unbind(link);
#endif
  link->flags &= (uint8_t)~TC_PIV_LINK_SECURED;
}

void tc_piv_link_session_lost(TC_PIV_link* link)
{
  tc_piv_link_unbind(link);
  link->flags |= TC_PIV_LINK_SM_LOST;
  link->flags &= (uint8_t)~(TC_PIV_LINK_VCI | TC_PIV_LINK_PIN_VERIFIED);
}

void TC_PIV_link_clear(TC_PIV_link* link)
{
  if (!link)
    return;
  tc_piv_link_unbind(link);
  tc_apdu_channel_clear(&link->channel);
  TC_secure_zero(link, sizeof *link);
}

int tc_piv_link_ready(const TC_PIV_link* link)
{
  return link && link->channel.transport.transmit;
}

int tc_piv_link_disjoint(const TC_PIV_link* link, const void* data, size_t length)
{
  if (!tc_internal_ranges_disjoint(data, length, link, sizeof *link) ||
      !tc_internal_ranges_disjoint(data, length, link->channel.scratch,
                                   link->channel.scratch_capacity))
    return 0;
#if TC_ENABLE_PIV_SM_APDU
  /* A bound session and its storage change during every protected command. */
  if (link->sm &&
      (!tc_internal_ranges_disjoint(data, length, link->sm, sizeof(TC_PIV_SM)) ||
       !tc_internal_ranges_disjoint(data, length, link->sm_workspace,
                                    link->sm_workspace ? sizeof(TC_PIV_SM_workspace) : 0) ||
       !tc_internal_ranges_disjoint(data, length, link->sm_scratch, link->sm_scratch_capacity)))
    return 0;
#endif
  return 1;
}

int tc_piv_response_valid(const TC_PIV_link* link, TC_buffer response, const void* out,
                          size_t out_length)
{
  return response.data && response.capacity >= TC_APDU_STATUS_BYTES &&
         tc_piv_link_disjoint(link, response.data, response.capacity) &&
         tc_internal_ranges_disjoint(response.data, response.capacity, out, out_length);
}

TC_PIV_result tc_piv_channel_result(TC_APDU_result result)
{
  return result == TC_APDU_OK || result == TC_APDU_INVALID || result == TC_APDU_LIMIT ||
                 result == TC_APDU_ARGUMENT || result == TC_APDU_UNSUPPORTED
             ? (TC_PIV_result)result
             : TC_PIV_ERROR;
}

static int sm_eligible(uint8_t ins)
{
  return ins == TC_PIV_INS_GET_DATA || ins == TC_PIV_INS_VERIFY ||
         ins == TC_PIV_INS_GENERAL_AUTHENTICATE;
}

static TC_PIV_result wire_prepare(TC_PIV_link* link, TC_PIV_command kind,
                                  const TC_APDU_command* command, TC_buffer response,
                                  tc_piv_wire_command* wire)
{
  /* A link with a lost session must never send a protected command in clear. */
  wire->secure =
      sm_eligible(command->ins) && (link->flags & (TC_PIV_LINK_SECURED | TC_PIV_LINK_SM_LOST)) != 0;
#if TC_ENABLE_PIV_SM_APDU
  if (wire->secure && (!(link->flags & TC_PIV_LINK_SECURED) || !link->security)) {
#else
  if (wire->secure) {
#endif
    TC_secure_zero(response.data, response.capacity);
    return TC_PIV_REFUSED;
  }
  link->command = (uint8_t)kind;
  link->status = 0;
#if TC_ENABLE_PIV_SM_APDU
  if (wire->secure) {
    const TC_PIV_result result = link->security->protect(link, command, response, &wire->command);
    if (result != TC_PIV_OK)
      return tc_piv_link_exchange_finish(link, response, NULL, result);
    return TC_PIV_OK;
  }
#endif
  wire->command = *command;
  return TC_PIV_OK;
}

static TC_APDU_length_format wire_format(const TC_PIV_link* link, const tc_piv_wire_command* wire)
{
  return wire->secure ? TC_APDU_SHORT : (TC_APDU_length_format)link->channel.format;
}

TC_PIV_result tc_piv_link_exchange_complete(TC_PIV_link* link, const tc_piv_wire_command* wire,
                                            TC_buffer response, TC_APDU_result result,
                                            TC_APDU_response* answer)
{
  TC_PIV_result exchanged = tc_piv_channel_result(result);
#if TC_ENABLE_PIV_SM_APDU
  if (wire->secure)
    exchanged = link->security->unprotect(link, &wire->command, response, result, answer);
#else
  (void)wire;
#endif
  return tc_piv_link_exchange_finish(link, response, answer, exchanged);
}

TC_PIV_result tc_piv_link_transceive(TC_PIV_link* link, TC_PIV_command kind,
                                     const TC_APDU_command* command, TC_buffer response,
                                     TC_APDU_response* out)
{
  tc_piv_wire_command wire;
  const TC_PIV_result prepared = wire_prepare(link, kind, command, response, &wire);
  if (prepared != TC_PIV_OK)
    return prepared;
  const TC_APDU_result received = tc_apdu_transceive_format(
      &link->channel, wire_format(link, &wire), &wire.command, response, out);
  return tc_piv_link_exchange_complete(link, &wire, response, received, out);
}

#if TC_APDU_ENABLE_CHANNEL
TC_PIV_result tc_piv_link_exchange_begin(TC_PIV_link* link, TC_PIV_command kind,
                                         const TC_APDU_command* command, TC_buffer response,
                                         tc_piv_wire_command* wire, TC_APDU_exchange* exchange,
                                         TC_APDU_transmission* send)
{
  const TC_PIV_result prepared = wire_prepare(link, kind, command, response, wire);
  if (prepared != TC_PIV_OK)
    return prepared;
  const TC_APDU_result started = tc_apdu_exchange_begin_format(
      &link->channel, wire_format(link, wire), exchange, &wire->command, response, 0, send);
  if (started == TC_APDU_OK)
    return TC_PIV_OK;
  return tc_piv_link_exchange_complete(link, wire, response, started, NULL);
}
#endif

TC_PIV_result tc_piv_link_exchange_finish(TC_PIV_link* link, TC_buffer response,
                                          const TC_APDU_response* out, TC_PIV_result result)
{
  if (result == TC_PIV_OK) {
    link->status = out->sw;
    return result;
  }
  /* The stopped channel cannot carry the session further, so its keys go now
   * (Part 2 4.3). */
#if TC_ENABLE_PIV_SM_APDU
  if (result == TC_PIV_ERROR && link->security)
    tc_piv_link_session_lost(link);
#endif
  /* Every failed exchange leaves no partial answer in the response. */
  TC_secure_zero(response.data, response.capacity);
  return result;
}

TC_PIV_result tc_piv_link_fail(TC_PIV_link* link, TC_buffer response, uint16_t status,
                               TC_PIV_result result)
{
  TC_secure_zero(response.data, response.capacity);
  link->status = status;
  return result;
}

#if TC_PIV_COMMAND_SELECTED(LINK_STATE)
void TC_PIV_link_info_get(const TC_PIV_link* link, TC_PIV_link_info* out)
{
  tc_piv_link_info_get(link, out);
}

uint16_t TC_PIV_link_status(const TC_PIV_link* link)
{
  return tc_piv_link_status(link);
}
#endif
#endif
