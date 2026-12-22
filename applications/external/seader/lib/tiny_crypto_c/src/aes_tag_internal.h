/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_AES_TAG_INTERNAL_H_
#define TC_AES_TAG_INTERNAL_H_

#include <tiny_crypto/aes.h>

/* A negative result rejects the length. Zero selects the standard entry
 * point and one selects the short-tag entry point. */
#if TC_AES_ENABLE_GCM
int tc_aes_gcm_tag_class(size_t length);
#endif
#if TC_AES_ENABLE_CCM
int tc_aes_ccm_tag_class(size_t length);
#endif
#if TC_AES_ENABLE_EAX
int tc_aes_eax_tag_class(size_t length);
#endif
#endif
