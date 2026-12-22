/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 * Private cross-algorithm helpers for library sources. */
#ifndef TC_ISO9797_INTERNAL_H_
#define TC_ISO9797_INTERNAL_H_
#include <stdint.h>
#include <string.h>

/* Write method 2 padding into a checked, nonempty output suffix. */
static inline void tc_internal_iso9797_pad80_write(uint8_t* suffix, size_t length)
{
  suffix[0] = 0x80;
  memset(suffix + 1, 0, length - 1);
}

/* Scan every byte of the final block. Keep the last nonzero byte as the
 * candidate even when it is invalid, so callers can finish authentication.
 * An all-zero block yields the full block size as its candidate padding. */
static inline unsigned tc_internal_iso9797_pad80_scan(const uint8_t* block, size_t block_size,
                                                      size_t* padding)
{
  unsigned seen = 0, valid = 0;
  size_t count = 0;
  while (block_size != 0) {
    const unsigned value = block[--block_size];
    const unsigned before = seen ^ 1u;
    count += before;
    valid |= before & (value == 0x80);
    seen |= value != 0;
  }
  *padding = count;
  return valid;
}

/* Return the padding length, or zero for a malformed block. */
static inline size_t tc_internal_iso9797_pad80_length(const uint8_t* block, size_t block_size)
{
  size_t padding;
  const unsigned valid = tc_internal_iso9797_pad80_scan(block, block_size, &padding);
  return padding & ((size_t)0 - valid);
}

#endif
