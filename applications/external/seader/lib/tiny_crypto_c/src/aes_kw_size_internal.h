/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_AES_KW_SIZE_INTERNAL_H_
#define TC_AES_KW_SIZE_INTERNAL_H_
#include <tiny_crypto/aes_kw.h>

/* Semiblock size in bytes: half of the 128-bit AES block (section 5.1). */
enum { TC_AES_KW_SEMIBLOCK = 8 };

/* length is a multiple of alignment in [min, max]. Passing max as a
 * uint64_t argument keeps 16 and 32-bit size_t builds free of constant
 * comparisons. */
static inline int tc_aes_kw_length_ok(size_t length, size_t min, uint64_t max, size_t alignment)
{
  return length >= min && length % alignment == 0 && (uint64_t)length <= max;
}

/* SP 800-38F sections 5.3.1 and 5.3.2. Zero denotes an invalid size. */
static inline size_t tc_aes_kw_wrap_size(size_t length, int padded)
{
  if (padded) {
    if (!tc_aes_kw_length_ok(length, 1u, TC_AES_KWP_MAX_KEY_DATA_BYTES, 1u) ||
        length > SIZE_MAX - 15u)
      return 0;
    return TC_AES_KWP_WRAPPED_BYTES(length);
  }

  if (!tc_aes_kw_length_ok(length, 2u * TC_AES_KW_SEMIBLOCK, TC_AES_KW_MAX_KEY_DATA_BYTES,
                           TC_AES_KW_SEMIBLOCK) ||
      length > SIZE_MAX - TC_AES_KW_SEMIBLOCK)
    return 0;
  return TC_AES_KW_WRAPPED_BYTES(length);
}

static inline size_t tc_aes_kw_unwrap_size(size_t length, int padded)
{
  const size_t min = (padded ? 2u : 3u) * TC_AES_KW_SEMIBLOCK;
  const uint64_t max = padded ? TC_AES_KWP_MAX_WRAPPED_BYTES : TC_AES_KW_MAX_WRAPPED_BYTES;
  return tc_aes_kw_length_ok(length, min, max, TC_AES_KW_SEMIBLOCK)
             ? TC_AES_KW_UNWRAPPED_BYTES(length)
             : 0;
}
#endif
