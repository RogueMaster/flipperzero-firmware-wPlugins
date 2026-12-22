/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include <tiny_crypto/gzip.h>
#if TC_ENABLE_GZIP
#include "inflate_internal.h"
#include "internal.h"

TC_GZIP_result TC_GZIP_decode(TC_bytes input, TC_GZIP_workspace* workspace, size_t* work,
                              TC_buffer output, size_t* output_length)
{
  if (!workspace || !work || !output_length)
    return TC_GZIP_ARGUMENT;
  const TC_bytes writes[] = {{output.data, output.capacity},
                             {(const uint8_t*)workspace, sizeof *workspace},
                             {(const uint8_t*)work, sizeof *work},
                             {(const uint8_t*)output_length, sizeof *output_length}};
  if (!tc_internal_writes_disjoint(writes, sizeof writes / sizeof *writes, &input, 1))
    return TC_GZIP_ARGUMENT;
  tc_inflate_output decoded = {output, 0};
  const TC_GZIP_result result = tc_gzip_decode(input, workspace, &decoded, work);
  TC_secure_zero(workspace, sizeof *workspace);
  if (result == TC_GZIP_OK)
    *output_length = decoded.length;
  else if (output.capacity)
    TC_secure_zero(output.data, output.capacity);
  return result;
}
#endif
