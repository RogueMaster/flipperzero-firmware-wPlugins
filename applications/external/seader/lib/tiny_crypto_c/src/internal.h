/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 * Private cross-algorithm helpers for library sources. */
#ifndef TINY_CRYPTO_INTERNAL_H_
#define TINY_CRYPTO_INTERNAL_H_

#include <tiny_crypto/common.h>
#include "byte_order_internal.h"
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#if defined(TC_TEST_MSAN_SECRET)
#include <sanitizer/msan_interface.h>
/* Tests may reveal a validity verdict after secret-independent arithmetic.
 * Production builds leave the value and its compiler data flow unchanged. */
#define TC_TEST_DECLASSIFY(value) __msan_unpoison(&(value), sizeof(value))
#else
#define TC_TEST_DECLASSIFY(value) ((void)sizeof(value))
#endif

/* Keep mask selection as arithmetic. Otherwise an optimizer may replace it
 * with a conditional pointer and load only the selected secret operand. */
static inline uint32_t tc_internal_mask_barrier(uint32_t mask)
{
#if defined(__GNUC__) || defined(__clang__)
#if defined(TC_TEST_MSAN_SECRET)
  /* MemorySanitizer checks inline assembly operands. Preserve the shadow
   * across the identity barrier so downstream uses still see it. */
  const uint32_t shadow_source = mask;
  __msan_unpoison(&mask, sizeof mask);
  __asm__ __volatile__("" : "+r"(mask));
  __msan_copy_shadow(&mask, &shadow_source, sizeof mask);
#else
  __asm__ __volatile__("" : "+r"(mask));
#endif
#else
  volatile uint32_t value = mask;
  mask = value;
#endif
  return mask;
}

/* Test whether two byte ranges are disjoint without forming end pointers.
 * Subtraction avoids wrap when a range begins near UINTPTR_MAX. */
static inline int tc_internal_ranges_disjoint(const void* a, size_t a_len, const void* b,
                                              size_t b_len)
{
  const uintptr_t pa = (uintptr_t)a;
  const uintptr_t pb = (uintptr_t)b;

  if (a_len == 0 || b_len == 0)
    return 1;
  if (pa < pb)
    return a_len <= (size_t)(pb - pa);
  return b_len <= (size_t)(pa - pb);
}

/* Compare a computed MAC with a received tag in constant time and wipe the
 * computed value. A failed computation reports TC_ERROR. A mismatch reports
 * TC_MISMATCH. */
static inline TC_status tc_internal_verify_tag(TC_status computed_status, uint8_t* computed,
                                               size_t computed_size, const uint8_t* tag,
                                               size_t tag_length)
{
  TC_status status = computed_status == TC_OK ? TC_ct_equal((TC_bytes){computed, tag_length},
                                                            (TC_bytes){tag, tag_length})
                                              : TC_ERROR;
  TC_secure_zero(computed, computed_size);
  return status;
}

/* Tag length policy for CCM, EAX, AES-CMAC and DES-CMAC. The default entry
 * points take TC_MIN_TAG_LEN..max_length bytes and the _short_tag entry points
 * take 1..TC_MIN_TAG_LEN - 1, so each valid length has exactly one entry
 * point. A zero-length tag is never accepted because it would compare equal
 * to any MAC. */
static inline int tc_internal_tag_length_allowed(size_t length, size_t max_length, int short_tag)
{
  if (length == 0 || length > max_length)
    return 0;
  return short_tag ? length < TC_MIN_TAG_LEN : length >= TC_MIN_TAG_LEN;
}

/* A span is valid when it has storage or is empty and its address range
 * stays below UINTPTR_MAX. */
static inline int tc_internal_span_valid(const void* data, size_t length)
{
  return (data != NULL || length == 0) && length <= UINTPTR_MAX - (uintptr_t)data;
}

/* Init overlap rule for every keyed context. An init input that is a valid
 * span inside the context fails init without the wipe, because the wipe
 * would destroy the caller's input. Every other init failure wipes the
 * context. An invalid span is never judged an overlap. */
static inline int tc_internal_init_input_inside(const void* ctx, size_t ctx_size, const void* data,
                                                size_t length)
{
  return tc_internal_span_valid(data, length) &&
         !tc_internal_ranges_disjoint(ctx, ctx_size, data, length);
}

/* Storage plan check for an operation that writes several regions. Every span
 * must be valid, the writable spans pairwise disjoint, and each writable span
 * disjoint from every input. Inputs may overlap one another. Pass the same
 * array as writable with no inputs to require every span to be disjoint. */
int tc_internal_writes_disjoint(const TC_bytes* writable, size_t count, const TC_bytes* input,
                                size_t inputs);

/* An array of count input spans is usable when the array is present or
 * empty, its byte size fits size_t, every span is valid, and the array and
 * every span are disjoint from output. An empty output skips the overlap
 * checks. Callers that write output before reading every part need this, so
 * that writing output cannot change a part or its descriptor. */
static inline int tc_internal_parts_valid(const TC_bytes* parts, size_t count, const void* output,
                                          size_t output_length)
{
  size_t i;
  if ((count != 0 && parts == NULL) || count > SIZE_MAX / sizeof *parts ||
      !tc_internal_ranges_disjoint(parts, count * sizeof *parts, output, output_length))
    return 0;
  for (i = 0; i < count; ++i)
    if (!tc_internal_span_valid(parts[i].data, parts[i].length) ||
        !tc_internal_ranges_disjoint(parts[i].data, parts[i].length, output, output_length))
      return 0;
  return 1;
}

static inline void tc_internal_xor(uint8_t* dst, const uint8_t* src, size_t length)
{
  size_t i;
  for (i = 0; i < length; ++i)
    dst[i] ^= src[i];
}

#endif /* TINY_CRYPTO_INTERNAL_H_ */
