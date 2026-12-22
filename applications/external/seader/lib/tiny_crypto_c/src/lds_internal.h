/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_LDS_INTERNAL_H_
#define TC_LDS_INTERNAL_H_

#include <tiny_crypto/lds.h>

#define TC_LDS_PUBLIC_ENABLED (TC_ENABLE_LDS || TC_ENABLE_PIV_OBJECTS)
#define TC_LDS_LEGACY_CONTENT                                                                      \
  ((TC_LDS_PUBLIC_ENABLED && (TC_LDS_OPERATIONS & TC_LDS_OP_CONTENT)) || TC_ENABLE_CREDENTIAL)
#define TC_LDS_NEEDS_CONTENT (TC_LDS_LEGACY_CONTENT || TC_ENABLE_PIV_SECURITY_AUTHENTICATION)
#define TC_LDS_NEEDS_CHECK                                                                         \
  ((TC_LDS_PUBLIC_ENABLED && TC_LDS_HASH_CHECK_ALGORITHMS) || TC_ENABLE_CREDENTIAL ||              \
   TC_PIV_SECURITY_DIGEST_HASH_ALGORITHMS)
#define TC_LDS_NEEDS_FIND                                                                          \
  ((TC_LDS_PUBLIC_ENABLED && (TC_LDS_OPERATIONS & TC_LDS_OP_HASH_FIND)) || TC_LDS_NEEDS_CHECK)
#define TC_LDS_NEEDS_READ                                                                          \
  ((TC_LDS_PUBLIC_ENABLED && (TC_LDS_OPERATIONS & TC_LDS_OP_READ)) || TC_LDS_NEEDS_CONTENT ||      \
   TC_LDS_NEEDS_FIND)

/* Shared engines for public parsing and composed credential verification. */
TC_TLV_result tc_lds_read(TC_bytes encoded, const TC_TLV_limits* limits, TC_TLV_frames frames,
                          size_t* work, TC_LDS_security_object* out);
TC_TLV_result tc_lds_read_content(TC_bytes octets, const TC_TLV_limits* limits,
                                  TC_TLV_frames frames, size_t* work, TC_buffer buffer,
                                  TC_LDS_security_object* out);
#if TC_ENABLE_PIV_SECURITY_AUTHENTICATION
TC_TLV_result tc_lds_read_content_profile(TC_bytes octets, TC_TLV_profile profile,
                                          const TC_TLV_limits* limits, TC_TLV_frames frames,
                                          size_t* work, TC_buffer buffer,
                                          TC_LDS_security_object* out);
#endif
#if TC_PIV_SECURITY_DIGEST_HASH_ALGORITHMS
TC_TLV_result tc_piv_security_hash_check(const TC_LDS_security_object* object, unsigned number,
                                         const TC_bytes* parts, size_t count,
                                         const TC_TLV_limits* limits, TC_TLV_frames frames,
                                         size_t* work, int* matched);
#endif
TC_TLV_result tc_lds_hash_find(const TC_LDS_security_object* object, unsigned number,
                               const TC_TLV_limits* limits, TC_TLV_frames frames, size_t* work,
                               TC_bytes* out);
TC_TLV_result tc_lds_hash_check(const TC_LDS_security_object* object, unsigned number,
                                const TC_bytes* parts, size_t count, const TC_TLV_limits* limits,
                                TC_TLV_frames frames, size_t* work, int* matched);

#endif
