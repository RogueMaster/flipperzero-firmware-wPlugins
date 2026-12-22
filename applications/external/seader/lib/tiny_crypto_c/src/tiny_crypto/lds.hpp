/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* C++ interface to lds.h. See docs/api.md for shared storage contracts. */
#ifndef TINY_CRYPTO_LDS_HPP_
#define TINY_CRYPTO_LDS_HPP_
#ifndef __cplusplus
#error Do not include lds.hpp in a C project, include lds.h instead
#endif

#include <tiny_crypto/common.hpp>
#include <tiny_crypto/lds.h>
#if TC_ENABLE_LDS || TC_ENABLE_PIV_OBJECTS
namespace tiny_crypto {
namespace lds {
#if TC_LDS_OPERATIONS & TC_LDS_OP_READ
/** Parse DER. The view borrows encoded. Authenticate CMS separately. */
TC_CPP_NODISCARD inline result read(bytes encoded, const TC_TLV_limits& limits,
                                    TC_TLV_frames frames, size_t& work,
                                    TC_LDS_security_object& out) noexcept
{
  return ::TC_LDS_read(encoded, &limits, frames, &work, &out);
}
#endif
#if TC_LDS_OPERATIONS & TC_LDS_OP_CONTENT
/** Keep both the CMS octets and join buffer stable while using the view. */
TC_CPP_NODISCARD inline result read_content(bytes octets, const TC_TLV_limits& limits,
                                            TC_TLV_frames frames, size_t& work, buffer joined,
                                            TC_LDS_security_object& out) noexcept
{
  return ::TC_LDS_read_content(octets, &limits, frames, &work, joined, &out);
}
#endif
#if TC_LDS_OPERATIONS & TC_LDS_OP_HASH_FIND
/** Borrow a digest by data group number. */
TC_CPP_NODISCARD inline result find_hash(const TC_LDS_security_object& object, unsigned number,
                                         const TC_TLV_limits& limits, TC_TLV_frames frames,
                                         size_t& work, bytes& out) noexcept
{
  return ::TC_LDS_hash_find(&object, number, &limits, frames, &work, &out);
}
#endif
#if TC_LDS_HASH_CHECK_ALGORITHMS
/** Check matched only after TC_TLV_OK. The input spans are hashed in order. */
TC_CPP_NODISCARD inline result check_hash(const TC_LDS_security_object& object, unsigned number,
                                          const bytes* parts, size_t count,
                                          const TC_TLV_limits& limits, TC_TLV_frames frames,
                                          size_t& work, int& matched) noexcept
{
  return ::TC_LDS_hash_check(&object, number, parts, count, &limits, frames, &work, &matched);
}
/** Compare a data group's encoded bytes with its digest in the security object. */
template <size_t N>
TC_CPP_NODISCARD inline result check_hash(const TC_LDS_security_object& object, unsigned number,
                                          const bytes (&parts)[N], const TC_TLV_limits& limits,
                                          TC_TLV_frames frames, size_t& work, int& matched) noexcept
{
  return check_hash(object, number, parts, N, limits, frames, work, matched);
}
#endif
} // namespace lds
} // namespace tiny_crypto
#endif
#endif
