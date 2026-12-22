/*
 * SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "internal.h"
#include <string.h>
#include <tiny_crypto/common.h>

int tc_internal_writes_disjoint(const TC_bytes* writable, size_t count, const TC_bytes* input,
                                size_t inputs)
{
  size_t i, j;
  if ((count && !writable) || (inputs && !input))
    return 0;
  for (j = 0; j < inputs; ++j)
    if (!tc_internal_span_valid(input[j].data, input[j].length))
      return 0;
  for (i = 0; i < count; ++i) {
    if (!tc_internal_span_valid(writable[i].data, writable[i].length))
      return 0;
    for (j = 0; j < i; ++j)
      if (!tc_internal_ranges_disjoint(writable[i].data, writable[i].length, writable[j].data,
                                       writable[j].length))
        return 0;
    for (j = 0; j < inputs; ++j)
      if (!tc_internal_ranges_disjoint(writable[i].data, writable[i].length, input[j].data,
                                       input[j].length))
        return 0;
  }
  return 1;
}

void TC_secure_zero(void* memory, size_t length)
{
  if (memory == NULL)
    return;
#if defined(__GNUC__) || defined(__clang__)
  /* The barrier consumes the pointer after the fill, so the compiler must
   * complete the stores: it cannot drop them as dead writes. */
  memset(memory, 0, length);
  __asm__ __volatile__("" : : "r"(memory) : "memory");
#else
  volatile uint8_t* bytes = (volatile uint8_t*)memory;
  size_t i;
  for (i = 0; i < length; ++i)
    bytes[i] = 0;
#endif
}

TC_status TC_ct_equal(TC_bytes a, TC_bytes b)
{
  /* Volatile keeps the full scan visible to the compiler. The loop count may
   * reveal length, which is part of this API's public contract. */
  volatile uint8_t difference = (uint8_t)(a.length != b.length);
  size_t i;
  const size_t length = a.length < b.length ? a.length : b.length;

  if ((a.length != 0 && a.data == NULL) || (b.length != 0 && b.data == NULL))
    return TC_ERROR;
  for (i = 0; i < length; ++i)
    difference = (uint8_t)(difference | (uint8_t)(a.data[i] ^ b.data[i]));
  return difference == 0 ? TC_OK : TC_MISMATCH;
}
