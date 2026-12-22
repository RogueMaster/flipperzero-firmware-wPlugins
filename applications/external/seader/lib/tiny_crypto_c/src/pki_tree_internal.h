/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_PKI_TREE_INTERNAL_H_
#define TC_PKI_TREE_INTERNAL_H_
#include "pki_internal.h"
#include <tiny_crypto/x509.h>
#include "pki_octets_internal.h"
#include "string_internal.h"

/* X.690 8.23.3 encodes restricted strings as implicit OCTET STRINGs. Child
 * tags are 04/24. Character boundaries need not coincide with chunk boundaries.
 * Callers preflight disjoint input/scratch. Callback output is provisional.
 * The string walker and the attribute and Name readers below it depend on
 * the X.509 attribute rules, so x509_name.c defines them. The element
 * readers live in pki_tree.c. */
TC_TLV_result tc_pki_string_walk(TC_bytes encoded, unsigned tag, TC_TLV_profile profile,
                                 const TC_TLV_limits* limits, const tc_pki_tree_workspace* tree,
                                 tc_asn1_string_consume consume, void* context, size_t* length);

/* Bound the scan before parsing. Successful reads charge only their object.
 * Failed reads consume the reserved allowance. Inputs and scratch are disjoint. */
TC_TLV_result tc_pki_tree_read(TC_bytes input, TC_TLV_profile profile, const TC_TLV_limits* limits,
                               const tc_pki_tree_workspace* workspace, TC_TLV_element* out);

TC_TLV_result tc_pki_tree_next(TC_TLV_reader* reader, const tc_pki_tree_workspace* workspace,
                               TC_TLV_element* out);

TC_TLV_result tc_pki_tree_field(TC_TLV_reader* reader, unsigned tag,
                                const tc_pki_tree_workspace* workspace, TC_TLV_element* out);

TC_TLV_result tc_pki_tree_open(TC_bytes input, unsigned tag, TC_TLV_profile profile,
                               const TC_TLV_limits* limits, const tc_pki_tree_workspace* workspace,
                               TC_TLV_reader* out);

typedef struct {
  TC_bytes oid, value;
} tc_pki_oid_value;

/* OID followed by at most one encoded value. The schema decides whether the
 * value is required and how to interpret it. */
TC_TLV_result tc_pki_tree_oid_value(TC_bytes input, unsigned tag, TC_TLV_profile profile,
                                    const TC_TLV_limits* limits,
                                    const tc_pki_tree_workspace* workspace, tc_pki_oid_value* out);

/* AlgorithmIdentifier parameters are optional. */
TC_TLV_result tc_pki_tree_algorithm(TC_bytes input, TC_TLV_profile profile,
                                    const TC_TLV_limits* limits,
                                    const tc_pki_tree_workspace* workspace, TC_DER_algorithm* out);
/* Read one attribute, retaining its encoded value for matching. This is the
 * BER-tolerant counterpart of TC_X509_attribute_next: it walks constructed
 * string encodings, which DER-only certificate parsing rejects. Both share
 * the attribute syntax checks. */
TC_TLV_result tc_pki_tree_attribute(TC_TLV_reader* reader, const tc_pki_tree_workspace* workspace,
                                    TC_X509_name_attribute* out);

/* Name ::= SEQUENCE OF SET OF AttributeTypeAndValue. BER permits unsorted sets. */
TC_TLV_result tc_pki_tree_name(TC_bytes input, TC_TLV_profile profile, const TC_TLV_limits* limits,
                               const tc_pki_tree_workspace* workspace);

/* Compare complete Names with independent framing profiles. Scratch is shared
 * across the two inputs. All writable storage must be disjoint.
 * matched changes only on OK. */
TC_TLV_result tc_pki_name_equal(TC_bytes left, TC_TLV_profile left_profile, TC_bytes right,
                                TC_TLV_profile right_profile, const TC_TLV_limits* limits,
                                const TC_X509_name_workspace* workspace,
                                const tc_pki_tree_workspace* tree, int* matched);
/* Compare DER Names with optional appended RDN contents, without concatenation.
 * Empty suffix spans mean no appended RDN. Storage/output rules match above. */
TC_TLV_result tc_pki_name_appended_equal(TC_bytes left, TC_bytes left_rdn, TC_bytes right,
                                         TC_bytes right_rdn, const TC_TLV_limits* limits,
                                         const TC_X509_name_workspace* workspace,
                                         const tc_pki_tree_workspace* tree, int* matched);
#endif
