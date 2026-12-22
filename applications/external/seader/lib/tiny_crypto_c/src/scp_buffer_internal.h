/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_SCP_BUFFER_INTERNAL_H_
#define TC_SCP_BUFFER_INTERNAL_H_

#include <tiny_crypto/scp.h>
#include "internal.h"

/* A response outside the pending host exchange leaves the session alone.
 * A failed EXTERNAL AUTHENTICATE during that exchange destroys its keys. */
typedef enum {
  TC_SCP_EXTERNAL_UNEXPECTED,
  TC_SCP_EXTERNAL_ABORT,
  TC_SCP_EXTERNAL_ACTIVATE
} tc_scp_external_action;

static inline tc_scp_external_action tc_scp_external_result(uint8_t role, int pending,
                                                            uint16_t status_word)
{
  if (role != TC_SCP_ROLE_HOST || !pending)
    return TC_SCP_EXTERNAL_UNEXPECTED;
  return status_word == 0x9000u ? TC_SCP_EXTERNAL_ACTIVATE : TC_SCP_EXTERNAL_ABORT;
}

/* A valid empty span has zero capacity. Reject malformed spans before
 * reporting capacity so callers can distinguish retryable short storage. */
static inline TC_SCP_result tc_scp_output_check(TC_buffer output, size_t required)
{
  if (!tc_internal_span_valid(output.data, output.capacity))
    return TC_SCP_ARGUMENT;
  return output.capacity < required ? TC_SCP_LIMIT : TC_SCP_OK;
}

#endif
