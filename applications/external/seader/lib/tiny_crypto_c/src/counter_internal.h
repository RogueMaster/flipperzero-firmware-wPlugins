/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 * Private cross-algorithm helpers for library sources. */
#ifndef TC_COUNTER_INTERNAL_H_
#define TC_COUNTER_INTERNAL_H_
#include <stddef.h>
#include <stdint.h>

/* Increment a big-endian counter. Returns 1 when it wraps to zero. */
static inline uint8_t tc_internal_increment_be(uint8_t* counter, size_t length)
{
  while (length != 0) {
    --length;
    if (++counter[length] != 0)
      return 0;
  }
  return 1;
}

/* Callers validate position <= block_length before counting new blocks. */
static inline size_t tc_internal_counter_blocks_needed(size_t length, size_t block_length,
                                                       size_t position)
{
  const size_t available = position < block_length ? block_length - position : 0;
  const size_t uncached = length > available ? length - available : 0;
  return uncached / block_length + (uncached % block_length != 0);
}

/* A fresh zero counter has the full 2^(8*length) block space remaining.
 * That count fits size_t only when length < sizeof(size_t). Other counters use
 * (2^n - counter) as the available count. exhausted is set once the counter
 * has wrapped, so a zero counter left by a wrap has no blocks remaining. */
static inline int tc_internal_counter_has_blocks(const uint8_t* counter, size_t length,
                                                 size_t needed, uint8_t exhausted)
{
  if (exhausted)
    return needed == 0;
  uint8_t remaining[16];
  size_t i;
  size_t first_size_byte;
  size_t blocks = 0;
  uint8_t carry = 0;
  uint8_t all_zero = 1;

  if (length > sizeof(remaining))
    return 0;
  for (i = length; i > 0; --i) {
    const size_t index = i - 1u;
    const unsigned diff = (unsigned)(0u - (unsigned)counter[index] - (unsigned)carry);
    remaining[index] = (uint8_t)diff;
    carry = (uint8_t)(counter[index] != 0 || carry != 0);
    all_zero = (uint8_t)(all_zero & (counter[index] == 0));
  }
  if (all_zero)
    return length >= sizeof(size_t) || needed <= ((size_t)1 << (8u * length));

  first_size_byte = length > sizeof(size_t) ? length - sizeof(size_t) : 0;
  for (i = 0; i < first_size_byte; ++i)
    if (remaining[i] != 0)
      return 1;
  for (i = first_size_byte; i < length; ++i)
    blocks = (blocks << 8) | remaining[i];
  return blocks >= needed;
}

#endif
