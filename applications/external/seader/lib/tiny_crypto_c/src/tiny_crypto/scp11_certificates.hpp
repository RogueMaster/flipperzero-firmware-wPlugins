/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* GlobalPlatform Amendment F v1.4 certificate and authorization readers.
 * Status codes and storage contracts follow scp.h. See docs/api.md and docs/scp.md. */
#ifndef TINY_CRYPTO_SCP11_CERTIFICATES_HPP_
#define TINY_CRYPTO_SCP11_CERTIFICATES_HPP_

#ifndef __cplusplus
#error Do not include scp11_certificates.hpp in a C project, include scp.h instead
#endif

#include <tiny_crypto/common.hpp>
#include <tiny_crypto/scp.h>

#if TC_ENABLE_SCP && TC_SCP_ENABLE_11
namespace tiny_crypto {
namespace scp11 {

typedef ::TC_SCP11_implementation implementation;
typedef ::TC_SCP11_certificate_store certificate_store;
typedef ::TC_SCP11_gp_certificate gp_certificate;
typedef ::TC_SCP11_x509_extension x509_extension;
typedef ::TC_SCP11_authorizations authorizations;

/** Only the implementation option octets of the protocol OID. Failure clears out. */
TC_CPP_NODISCARD inline result read_implementation(bytes encoded, implementation& out) noexcept
{
  return ::TC_SCP11_implementation_parse(encoded, &out);
}

/** Parse the complete BF21 response data without status bytes. The borrowed
 * certificate views require stable input and separate chain validation. */
TC_CPP_NODISCARD inline result read_certificate_store(bytes encoded, size_t max_certificates,
                                                      certificate_store& out) noexcept
{
  return ::TC_SCP11_certificate_store_parse(encoded, max_certificates, &out);
}

/** Return borrowed certificate spans in wire order, with the leaf last.
 * Framing and capacity failures preserve both chain and count. */
TC_CPP_NODISCARD inline result read_certificate_chain(bytes encoded, bytes* chain, size_t capacity,
                                                      size_t& count) noexcept
{
  return ::TC_SCP11_certificate_store_chain(encoded, chain, capacity, &count);
}

/** Parse the certificate sequence into borrowed views. Retain the encoded bytes during
 * validation. */
template <size_t N>
TC_CPP_NODISCARD inline result read_certificate_chain(bytes encoded, bytes (&chain)[N],
                                                      size_t& count) noexcept
{
  return read_certificate_chain(encoded, chain, N, count);
}

/** The signed_data span retains the exact original field encodings. */
TC_CPP_NODISCARD inline result read_gp_certificate(bytes encoded, gp_certificate& out) noexcept
{
  return ::TC_SCP11_gp_certificate_parse(encoded, &out);
}

/** Pass the OID contents and extnValue contents from the X.509 reader.
 * The result borrows value. Validate the path before using its grants. */
TC_CPP_NODISCARD inline result read_x509_extension(bytes oid, bool critical, bytes value,
                                                   x509_extension& out) noexcept
{
  return ::TC_SCP11_x509_extension_parse(oid, critical, value, &out);
}

/** BF20 template contents. All returned spans borrow value. */
TC_CPP_NODISCARD inline result read_authorizations(bytes value, authorizations& out) noexcept
{
  return ::TC_SCP11_authorizations_parse(value, &out);
}

/** Each check covers one rule. Apply every rule required by the command and
 * enforce the Security Domain's own privileges independently. */
TC_CPP_NODISCARD inline result match_aid(const authorizations& rules, ::TC_SCP11_aid_rule rule,
                                         bytes aid) noexcept
{
  return ::TC_SCP11_authorizations_match_aid(&rules, rule, aid);
}

/** Check a validated three-byte GlobalPlatform privilege field against the BF20 grant. The
 * Security Domain must also enforce its own privileges. */
TC_CPP_NODISCARD inline result check_privileges(const authorizations& rules,
                                                bytes requested) noexcept
{
  return ::TC_SCP11_authorizations_check_privileges(&rules, requested);
}

/** Supply the effective cumulative grant in bytes. Omit the grant when the
 * Security Domain has neither a requested nor an inherited grant. */
TC_CPP_NODISCARD inline result check_memory(const authorizations& rules,
                                            ::TC_SCP11_memory_kind kind, uint32_t grant) noexcept
{
  return ::TC_SCP11_authorizations_check_memory(&rules, kind, &grant);
}

/** Check a new Security Domain's effective cumulative memory grant against the BF20 ceiling.
 * Supply the requested or inherited grant in bytes, or NULL if neither exists. */
TC_CPP_NODISCARD inline result check_memory(const authorizations& rules,
                                            ::TC_SCP11_memory_kind kind) noexcept
{
  return ::TC_SCP11_authorizations_check_memory(&rules, kind, nullptr);
}

/** Supply one complete, reassembled STORE DATA field. */
TC_CPP_NODISCARD inline result check_store_data(const authorizations& rules,
                                                ::TC_SCP11_store_data_format format,
                                                bytes data) noexcept
{
  return ::TC_SCP11_authorizations_store_data(&rules, format, data);
}

} // namespace scp11
} // namespace tiny_crypto
#endif
#endif
