/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Sorting and duplicate detection over borrowed spans. */
#include <tiny_crypto/common.h>
#if TC_X509_NEEDS_CERTIFICATE || TC_X509_NEEDS_CRL_EXTENSIONS
#include "pki_spans_internal.h"

static TC_TLV_result tc_pki_span_sift(TC_bytes* values, size_t count, size_t root, size_t* work)
{
  while (root < count / 2) {
    size_t child = root * 2 + 1;
    int order;
    TC_bytes saved;
    TC_TLV_result result;
    if (child + 1 < count) {
      result = tc_pki_span_compare(values[child], values[child + 1], work, &order);
      if (result != TC_TLV_OK)
        return result;
      if (order < 0)
        ++child;
    }
    result = tc_pki_span_compare(values[root], values[child], work, &order);
    if (result != TC_TLV_OK)
      return result;
    if (order >= 0)
      break;
    saved = values[root];
    values[root] = values[child];
    values[child] = saved;
    root = child;
  }
  return TC_TLV_OK;
}

TC_TLV_result tc_pki_spans_unique(TC_bytes* values, size_t count, size_t* work)
{
  TC_TLV_result result;
  size_t i;
  if (!values && count)
    return TC_TLV_ARGUMENT;
  for (i = count / 2; i; --i) {
    result = tc_pki_span_sift(values, count, i - 1, work);
    if (result != TC_TLV_OK)
      return result;
  }
  for (i = count; i > 1; --i) {
    TC_bytes saved = values[0];
    values[0] = values[i - 1];
    values[i - 1] = saved;
    result = tc_pki_span_sift(values, i - 1, 0, work);
    if (result != TC_TLV_OK)
      return result;
  }
  for (i = 1; i < count; ++i) {
    int order;
    result = tc_pki_span_compare(values[i - 1], values[i], work, &order);
    if (result != TC_TLV_OK)
      return result;
    if (!order)
      return TC_TLV_INVALID;
  }
  return TC_TLV_OK;
}
#endif
