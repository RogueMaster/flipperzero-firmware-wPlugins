/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_TWIC_CCL_INTERNAL_H_
#define TC_TWIC_CCL_INTERNAL_H_
#include <tiny_crypto/twic_ccl.h>

#if TC_CCL_NEEDS_MEMORY
/* Validate an image and borrow its descriptor for the lifetime of the index. */
TC_TWIC_CCL_result tc_twic_ccl_index_from_memory(const TC_bytes* image, size_t max_records,
                                                 TC_TWIC_CCL_index* out);
#endif
#endif
