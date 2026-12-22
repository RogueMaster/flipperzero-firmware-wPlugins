/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_PKI_SOURCE_INTERNAL_H_
#define TC_PKI_SOURCE_INTERNAL_H_
#include <tiny_crypto/x509_store.h>
#include "pki_storage_internal.h"

/* Shared guarded readers for path discovery and OCSP delegate candidates. */

typedef struct {
  void* context;
  size_t count;
  TC_TLV_result (*read)(void* context, size_t index, size_t* work, TC_bytes* out);
} tc_pki_record_source;

/* Callback bytes remain borrowed. The boundary caller checks their overlap
 * with its scratch before parsing. Invalid records leave out unchanged. */
TC_TLV_result tc_pki_record_read(const tc_pki_record_source* source, size_t index, size_t* work,
                                 TC_bytes* out);

TC_TLV_result tc_pki_source_candidate(const TC_X509_store_source* source, size_t index,
                                      size_t* work, TC_bytes* out);

/* Borrow source metadata and the caller's writable-range list for one operation. */
typedef struct {
  const tc_pki_record_source* source;
  const TC_bytes* writes;
  size_t write_count;
} tc_pki_record_guard;

/* Check returned bytes before a parser can use overlapping scratch. */
TC_TLV_result tc_pki_record_guard_read(void* context, size_t index, size_t* work, TC_bytes* out);

typedef struct {
  const TC_X509_store_source* source;
  const TC_bytes* writes;
  size_t write_count;
} tc_pki_source_guard;

static inline TC_TLV_result tc_pki_source_guard_input(const tc_pki_source_guard* guard,
                                                      TC_bytes input, size_t* work)
{
  return tc_pki_storage_input(guard->writes, guard->write_count, input, work);
}

/* Returned records must remain separate from every consumer's scratch/output.
 * Failed checks preserve out. Callback state and work are provisional. */
TC_TLV_result tc_pki_source_guard_candidate(void* context, size_t index, size_t* work,
                                            TC_bytes* out);

TC_TLV_result tc_pki_source_guard_anchor(void* context, size_t index, size_t* work,
                                         TC_X509_store_anchor* out);

/* The returned source borrows guard and its writable spans for the call.
 * Keep all three objects alive until candidate and anchor reads finish. */
TC_X509_store_source tc_pki_source_guard_bind(tc_pki_source_guard* guard);

typedef struct {
  const TC_X509_store_source* source;
  size_t anchor_index;
} tc_pki_anchor_source;

/* Borrow all candidates but expose only one anchor, at view index zero.
 * Keep the original source snapshot and this context alive and unchanged.
 * Results use the view's anchor index. The context retains the original index.
 * Input/context/output storage must be disjoint. Outputs change only on OK.
 * Path-build callback guards still validate the forwarded anchor record. */
TC_TLV_result tc_pki_source_select_anchor(const TC_X509_store_source* source, size_t anchor_index,
                                          tc_pki_anchor_source* context, TC_X509_store_source* out);
/* Keep source failures sticky while a search retries candidate paths. */
typedef struct {
  tc_pki_source_guard guard;
  int* failed;
} tc_pki_source_status_guard;

TC_TLV_result tc_pki_source_status_candidate(void* context, size_t index, size_t* work,
                                             TC_bytes* out);

TC_TLV_result tc_pki_source_status_anchor(void* context, size_t index, size_t* work,
                                          TC_X509_store_anchor* out);
#endif
