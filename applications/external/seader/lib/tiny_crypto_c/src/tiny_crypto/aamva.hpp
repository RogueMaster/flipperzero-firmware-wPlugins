/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* AAMVA directory and text field lookup. Borrowing and result contracts
 * follow aamva.h and docs/api.md. Guide: docs/twic-barcode.md. */
#ifndef TINY_CRYPTO_AAMVA_HPP_
#define TINY_CRYPTO_AAMVA_HPP_

#ifndef __cplusplus
#error Do not include aamva.hpp in a C project, include aamva.h instead
#endif

#include <tiny_crypto/common.hpp>
#include <tiny_crypto/aamva.h>

#if TC_ENABLE_AAMVA
namespace tiny_crypto {
namespace aamva {

namespace detail {
/** Accept a fixed-width identifier or its NUL-terminated string literal.
 * A longer identifier must never match by prefix. */
template <size_t Width, size_t N>
TC_CPP_NODISCARD inline bool exact_width(const char (&code)[N]) noexcept
{
  static_assert(N == Width || N == Width + 1, "incorrect AAMVA identifier width");
  return N == Width || code[N - 1] == '\0';
}
} // namespace detail

#if TC_FORMAT_SELECTED(AAMVA_SUBFILE)
/** The subfile borrows the input, including its two-letter designator and final CR. */
template <size_t N>
TC_CPP_NODISCARD inline result find_subfile(bytes encoded, const char (&designator)[N],
                                            bytes& subfile) noexcept
{
  if (!detail::exact_width<2>(designator))
    return TC_TLV_ARGUMENT;
  return ::TC_AAMVA_subfile_find(encoded, designator, &subfile);
}
#endif

#if TC_FORMAT_SELECTED(AAMVA_FIELD)
/** The value borrows the subfile. Missing fields return TC_TLV_END, even when
 * a present field could have an empty value. */
template <size_t N>
TC_CPP_NODISCARD inline result find_field(bytes subfile, const char (&identifier)[N],
                                          bytes& value) noexcept
{
  if (!detail::exact_width<3>(identifier))
    return TC_TLV_ARGUMENT;
  return ::TC_AAMVA_field_find(subfile, identifier, &value);
}
#endif

} // namespace aamva
} // namespace tiny_crypto
#endif
#endif
