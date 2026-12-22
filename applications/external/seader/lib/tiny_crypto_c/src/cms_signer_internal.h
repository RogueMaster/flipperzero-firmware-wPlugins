/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_CMS_SIGNER_INTERNAL_H_
#define TC_CMS_SIGNER_INTERNAL_H_
#include <tiny_crypto/cms.h>

#if TC_CMS_NEEDS_CHECKED_SIGNER
/* Read a complete SignerInfo for verification. Output spans borrow encoded.
 * The frames, work and output must be disjoint from encoded and each other. */
TC_TLV_result tc_cms_signer_info_read_checked(TC_bytes encoded,
                                              const TC_CMS_verification_policy* policy,
                                              const TC_TLV_limits* limits, TC_TLV_frames frames,
                                              size_t* work, TC_CMS_signer_info* out);
#endif

#endif
