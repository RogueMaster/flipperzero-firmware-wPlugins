/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* Discovery Object read over the card link (SP 800-73-5 Part 1 section
 * 3.3.2, Part 2 section 3.1.2). */
#include <tiny_crypto/piv_vci.h>
#if TC_ENABLE_PIV_VCI
#include "internal.h"
#include "piv_vci_internal.h"
#include "piv_discovery_internal.h"

static const uint8_t discovery_tag[] = {0x7e};

static int discovery_request_valid(const TC_PIV_link* link, TC_PIV_discovery_profile profile,
                                   TC_buffer response, const TC_PIV_discovery* out)
{
  return tc_piv_link_ready(link) && out && tc_piv_discovery_profile_known(profile) &&
         tc_piv_response_valid(link, response, out, sizeof *out);
}

static TC_PIV_result discovery_finish(TC_PIV_link* link, TC_PIV_discovery_profile profile,
                                      TC_buffer response, uint8_t secured,
                                      const TC_PIV_data_object* object, TC_PIV_discovery* out)
{
  /* An empty form means the card announces no policy (TWIC Part 2 v5
   * section 3.3.6). */
  if (!object->value.length)
    return tc_piv_link_fail(link, response, link->status, TC_PIV_UNSUPPORTED);
  /* The PIV application answers with 7E itself (Part 2 section 3.1.2). The
   * TWIC application may wrap it in 53. */
  const TC_bytes encoded = object->form == TC_PIV_FORM_CONTAINER ? object->value : object->encoded;
  TC_PIV_discovery discovery;
  if (tc_piv_discovery_read(encoded, profile, &discovery) != TC_TLV_OK)
    return tc_piv_link_fail(link, response, 0, TC_PIV_INVALID);
  discovery.secured = secured;
  *out = discovery;
  return TC_PIV_OK;
}
TC_PIV_result TC_PIV_discovery_get(TC_PIV_link* link, TC_PIV_discovery_profile profile,
                                   TC_buffer response, TC_PIV_discovery* out)
{
  if (!discovery_request_valid(link, profile, response, out))
    return TC_PIV_ARGUMENT;
  /* Record how the GET DATA response will be protected before sending it. */
  const uint8_t secured = (link->flags & TC_PIV_LINK_SECURED) != 0;
  TC_PIV_data_object object;
  const TC_PIV_result result =
      tc_piv_get_data(link, (TC_bytes){discovery_tag, sizeof discovery_tag}, response, &object);
  return result == TC_PIV_OK ? discovery_finish(link, profile, response, secured, &object, out)
                             : result;
}

#if TC_APDU_ENABLE_CHANNEL
TC_PIV_result tc_piv_discovery_begin(TC_PIV_link* link, TC_PIV_discovery_profile profile,
                                     TC_buffer response, TC_PIV_discovery* out,
                                     tc_piv_discovery_exchange* state, TC_APDU_exchange* exchange,
                                     TC_APDU_transmission* send)
{
  if (!discovery_request_valid(link, profile, response, out))
    return TC_PIV_ARGUMENT;
  state->secured = (link->flags & TC_PIV_LINK_SECURED) != 0;
  TC_PIV_data_object object;
  return tc_piv_get_data_begin(link, (TC_bytes){discovery_tag, sizeof discovery_tag}, response,
                               &object, &state->wire,
                               (TC_buffer){state->command, sizeof state->command}, exchange, send);
}

TC_PIV_result tc_piv_discovery_finish(TC_PIV_link* link, TC_PIV_discovery_profile profile,
                                      TC_buffer response, TC_PIV_discovery* out,
                                      const tc_piv_discovery_exchange* state, TC_APDU_result result,
                                      const TC_APDU_response* answer)
{
  TC_PIV_data_object object;
  const TC_PIV_result read =
      tc_piv_get_data_finish(link, (TC_bytes){discovery_tag, sizeof discovery_tag}, response,
                             &object, &state->wire, result, answer);
  return read == TC_PIV_OK ? discovery_finish(link, profile, response, state->secured, &object, out)
                           : read;
}
#endif
#endif
