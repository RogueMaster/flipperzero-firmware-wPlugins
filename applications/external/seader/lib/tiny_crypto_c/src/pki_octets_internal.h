/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_PKI_OCTETS_INTERNAL_H_
#define TC_PKI_OCTETS_INTERNAL_H_
#include "pki_internal.h"
#include "pki_budget_internal.h"

/* The X.509 feature builds the readers from pki_octets.c. */

typedef TC_TLV_result (*tc_pki_octets_consume)(void* context, TC_bytes bytes);

/* Visit only primitive value bytes, in order, including nested BER chunks.
 * Headers/EOC are excluded. Callback state is provisional until OK. Discard
 * it on error. Input, frames, work and callback state must be disjoint. */
TC_TLV_result tc_pki_octets_implicit(TC_bytes encoded, unsigned root_tag, TC_TLV_profile profile,
                                     const TC_TLV_limits* limits, const tc_pki_tree_workspace* tree,
                                     tc_pki_octets_consume consume, void* context);

static inline TC_TLV_result tc_pki_octets(TC_bytes encoded, TC_TLV_profile profile,
                                          const TC_TLV_limits* limits,
                                          const tc_pki_tree_workspace* tree,
                                          tc_pki_octets_consume consume, void* context)
{
  return tc_pki_octets_implicit(encoded, 4, profile, limits, tree, consume, context);
}

/* Compare chunk contents without flattening them. Complete framing is checked
 * even after a mismatch. Identifiers are public, so comparison is variable-time.
 * Callers preflight disjoint inputs and writable ranges. */
TC_TLV_result tc_pki_octets_equal(TC_bytes encoded, unsigned root_tag, TC_bytes expected,
                                  TC_TLV_profile profile, const TC_TLV_limits* limits,
                                  const tc_pki_tree_workspace* tree, int* out);
typedef struct {
  TC_bytes first;
  size_t length;
  size_t chunks;
  uint8_t* buffer;
  size_t buffer_size;
  size_t* work;
} tc_pki_octets_storage;

TC_TLV_result tc_pki_octets_store_chunk(void* context, TC_bytes bytes);

/* Borrow a single chunk. Join multiple chunks in scratch. Input must stay
 * unchanged across both passes. All writable ranges must be disjoint.
 * Output changes only on success. Scratch contents are provisional on error. */
TC_TLV_result tc_pki_octets_contiguous(TC_bytes encoded, unsigned root_tag, TC_TLV_profile profile,
                                       const TC_TLV_limits* limits,
                                       const tc_pki_tree_workspace* tree, TC_buffer scratch,
                                       TC_bytes* out);
#endif
