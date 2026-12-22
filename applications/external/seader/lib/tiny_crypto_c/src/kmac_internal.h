/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_KMAC_INTERNAL_H_
#define TC_KMAC_INTERNAL_H_
#include "internal.h"

static inline int tc_kmac_length(size_t len)
{
#if SIZE_MAX > UINT64_MAX / 8
  return len <= UINT64_MAX / 8;
#else
  /* size_t cannot exceed the limit, so len needs no comparison. */
  (void)len;
  return 1;
#endif
}

/* A span is usable when it has storage or is empty, and its bit length fits
 * the 64-bit encodings of SP 800-185 section 2.3.1. */
static inline int tc_kmac_span(const void* data, size_t length)
{
  return tc_internal_span_valid(data, length) && tc_kmac_length(length);
}

/* SP 800-185 section 8.4.2: a KMAC tag holds at least 32 bits. short_tag
 * selects TC_HASH_MAC_MIN_TAG_LEN..TC_MIN_TAG_LEN - 1, and the default calls
 * take TC_MIN_TAG_LEN and longer. */
static inline int tc_kmac_tag_length_allowed(size_t length, int short_tag)
{
  return length >= TC_HASH_MAC_MIN_TAG_LEN &&
         tc_internal_tag_length_allowed(length, SIZE_MAX, short_tag);
}
#endif
