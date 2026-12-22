/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_X509_SEARCH_BUDGET_INTERNAL_H_
#define TC_X509_SEARCH_BUDGET_INTERNAL_H_
#include <tiny_crypto/x509_path.h>

/* The caller's remaining work overrides options.max_work for this search.
 * Keep work disjoint from inputs, scratch and out.
 * Storage preflight failures leave work unchanged. Search failures consume it.
 * Returned work_used covers this call only. */
TC_X509_path_status tc_x509_path_build_work(TC_bytes target, const TC_X509_store_source* source,
                                            const TC_X509_path_options* options,
                                            const TC_X509_path_workspace* validation,
                                            const TC_X509_search_workspace* search, size_t* work,
                                            TC_X509_search_report* out);
#endif
