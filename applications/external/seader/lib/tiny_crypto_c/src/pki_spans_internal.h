/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_PKI_SPANS_INTERNAL_H_
#define TC_PKI_SPANS_INTERNAL_H_
#include "pki_internal.h"

static inline TC_TLV_result tc_pki_span_compare(TC_bytes a, TC_bytes b, size_t* work, int* order)
{
  size_t common = a.length < b.length ? a.length : b.length;
  if (work) {
    if (!*work || common > *work - 1) {
      *work = 0;
      return TC_TLV_LIMIT;
    }
    *work -= common + 1;
  }
  *order = tc_pki_compare(a, b);
  return TC_TLV_OK;
}

/* Heapsort caller-owned spans, then reject duplicates. No encoded bytes move.
 * Scratch may be partially sorted on error. NULL work selects an unmetered
 * scan for callers that already impose their own resource bounds. Defined
 * in pki_spans.c. */
TC_TLV_result tc_pki_spans_unique(TC_bytes* values, size_t count, size_t* work);
#endif
