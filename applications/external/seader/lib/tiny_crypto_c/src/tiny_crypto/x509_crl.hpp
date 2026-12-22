/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* DER CRL readers and indexing (RFC 5280 section 5). Ownership and failure
 * contracts follow x509_crl.h. Revocation resolution is a separate operation.
 * See docs/api.md for the shared result and buffer contracts. */
#ifndef TINY_CRYPTO_X509_CRL_HPP_
#define TINY_CRYPTO_X509_CRL_HPP_

#ifndef __cplusplus
#error Do not include x509_crl.hpp in a C project, include x509_crl.h instead
#endif

#include <tiny_crypto/x509.hpp>
#include <tiny_crypto/x509_crl.h>

namespace tiny_crypto {
namespace x509 {

typedef ::TC_X509_crl crl;
typedef ::TC_X509_crl_extensions crl_extensions;
typedef ::TC_X509_crl_record crl_record;
typedef ::TC_X509_crl_index crl_index;

#if TC_ENABLE_X509_CRL_READ || TC_ENABLE_X509_REVOCATION
/** Encodings remain borrowed. Work and scratch may change even on failure. */
TC_CPP_NODISCARD inline result read_crl(bytes encoded, const limits& bounds, ::TC_TLV_frames frames,
                                        size_t& work, crl& out) noexcept
{
  return ::TC_X509_crl_read(encoded, &bounds, frames, &work, &out);
}
/** Parse a certificate revocation list into borrowed fields. Verify its issuer and signature
 * separately. */
template <size_t N>
TC_CPP_NODISCARD inline result read_crl(bytes encoded, const limits& bounds,
                                        ::TC_TLV_frame (&frames)[N], size_t& work,
                                        crl& out) noexcept
{
  return read_crl(encoded, bounds, {frames, N}, work, out);
}
#endif

#if TC_ENABLE_X509_CRL_EXTENSIONS || TC_ENABLE_X509_REVOCATION
/** Read crl.extensions, or {nullptr, 0} when absent (RFC 5280 section 5.2). present and critical
 * use the TC_X509_CRL_EXT masks. */
TC_CPP_NODISCARD inline result read_crl_extensions(bytes encoded, const limits& bounds,
                                                   const workspace& scratch, size_t& work,
                                                   crl_extensions& out) noexcept
{
  return ::TC_X509_crl_extensions_read(encoded, &bounds, &scratch, &work, &out);
}
#endif

#if TC_X509_NEEDS_CRL_INDEX
/** Keep records and each encoded CRL stable while the index is used.
 * Inspect each record's policy separately, even after successful indexing. */
TC_CPP_NODISCARD inline result index_crls(const bytes* encoded, size_t count, const limits& bounds,
                                          const workspace& scratch, size_t& work,
                                          crl_record* records, size_t capacity,
                                          crl_index& out) noexcept
{
  return ::TC_X509_crl_index_init(encoded, count, &bounds, &scratch, &work, records, capacity,
                                  &out);
}
/** Build a lookup over the supplied CRLs. Retain their encodings for as long as the index is
 * in use. */
template <size_t Count, size_t Capacity>
TC_CPP_NODISCARD inline result index_crls(const bytes (&encoded)[Count], const limits& bounds,
                                          const workspace& scratch, size_t& work,
                                          crl_record (&records)[Capacity], crl_index& out) noexcept
{
  return index_crls(encoded, Count, bounds, scratch, work, records, Capacity, out);
}
#endif

} // namespace x509
} // namespace tiny_crypto
#endif
