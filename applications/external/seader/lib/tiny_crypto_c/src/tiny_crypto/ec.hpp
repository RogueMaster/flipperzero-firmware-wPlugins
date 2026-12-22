/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* EC wrappers for ec.h.
 * Contracts, statuses and lifetimes follow the C header. Conventions:
 * docs/cpp.md. Library-wide contracts: docs/api.md. */
#ifndef TINY_CRYPTO_EC_HPP_
#define TINY_CRYPTO_EC_HPP_

#ifndef __cplusplus
#error Do not include ec.hpp in a C project, include ec.h instead
#endif

#include <tiny_crypto/common.hpp>
#include <tiny_crypto/ec.h>
#if TC_ENABLE_EC

namespace tiny_crypto {
typedef ::TC_EC_curve ec_curve;
typedef ::TC_EC_result ec_result;
typedef ::TC_EC_execution ec_execution;
typedef ::TC_ECDSA_sign_options ecdsa_sign_options;
typedef ::TC_EC_workspace ec_workspace;
typedef ::TC_ECDSA_workspace ecdsa_workspace;

/* Thin wrappers over the C API. Contracts, statuses and work rules match
 * <tiny_crypto/ec.h>. Output arrays select their capacity from N. */
#if TC_EC_PUBLIC_OPERATIONS
/** Bytes in one coordinate or private scalar of curve. Zero for a curve that is disabled in
 * this build. */
TC_CPP_NODISCARD inline size_t ec_coordinate_bytes(ec_curve curve) noexcept
{
  return ::TC_EC_coordinate_bytes(curve);
}
/** Work units for one operation, or one attempt of a randomized operation, on curve. A scalar
 * multiplication or a modular inversion costs one unit per curve bit. */
TC_CPP_NODISCARD inline uint32_t ec_operation_work(ec_curve curve,
                                                   TC_EC_operation operation) noexcept
{
  return ::TC_EC_operation_work(curve, operation);
}
#endif
#if TC_EC_POINT_MASK
/** Sum left + right. TC_EC_OPERATION_POINT_ADD costs curve bits + 2. */
TC_CPP_NODISCARD inline ec_result ec_point_add(ec_curve curve, bytes left, bytes right,
                                               buffer output, ec_workspace& workspace,
                                               TC_work_budget& work) noexcept
{
  return ::TC_EC_point_add(curve, left, right, output, &workspace, &work);
}
/** Add two encoded points on the selected curve and return the complete point in caller
 * storage. */
template <size_t N>
TC_CPP_NODISCARD inline ec_result ec_point_add(ec_curve curve, bytes left, bytes right,
                                               uint8_t (&output)[N], ec_workspace& workspace,
                                               TC_work_budget& work) noexcept
{
  return ec_point_add(curve, left, right, buffer{output, N}, workspace, work);
}
/** Product scalar * base. TC_EC_OPERATION_POINT_MULTIPLY costs 2 * curve bits + 1. */
TC_CPP_NODISCARD inline ec_result ec_point_multiply(ec_curve curve, bytes scalar, bytes base,
                                                    buffer output, ec_workspace& workspace,
                                                    TC_work_budget& work) noexcept
{
  return ::TC_EC_point_multiply(curve, scalar, base, output, &workspace, &work);
}
/** Multiply the base point by a scalar and write both coordinates of the product. */
template <size_t N>
TC_CPP_NODISCARD inline ec_result ec_point_multiply(ec_curve curve, bytes scalar, bytes base,
                                                    uint8_t (&output)[N], ec_workspace& workspace,
                                                    TC_work_budget& work) noexcept
{
  return ec_point_multiply(curve, scalar, base, buffer{output, N}, workspace, work);
}
#endif
#if TC_EC_PUBLIC_MASK
/** Derive the SEC 1 public key Q = dG for private scalar d (SEC 1 section 3.2.1).
 * public_key.capacity is at least 1 + 2w, and exactly 1 + 2w bytes are written, only on
 * TC_EC_OK. */
TC_CPP_NODISCARD inline ec_result ec_public_key(ec_curve curve, bytes private_key,
                                                buffer public_key, ec_workspace& workspace,
                                                TC_work_budget& work) noexcept
{
  return ::TC_EC_public_key(curve, private_key, public_key, &workspace, &work);
}
/** Derive the public point corresponding to the private scalar on the selected curve. */
template <size_t N>
TC_CPP_NODISCARD inline ec_result ec_public_key(ec_curve curve, bytes private_key,
                                                uint8_t (&public_key)[N], ec_workspace& workspace,
                                                TC_work_budget& work) noexcept
{
  return ec_public_key(curve, private_key, buffer{public_key, N}, workspace, work);
}
#endif
#if TC_EC_GENERATE_MASK
/** Generate a private scalar uniform in [1, n - 1] and its SEC 1 public key (SEC 1 section
 * 3.2.1). */
TC_CPP_NODISCARD inline ec_result ec_generate_key_pair(ec_curve curve, buffer private_key,
                                                       buffer public_key, ec_workspace& workspace,
                                                       ec_execution& execution) noexcept
{
  return ::TC_EC_generate_key_pair(curve, private_key, public_key, &workspace, &execution);
}
/** Generate a private key and matching public point using the supplied entropy source and
 * work budget. */
template <size_t P, size_t Q>
TC_CPP_NODISCARD inline ec_result
ec_generate_key_pair(ec_curve curve, uint8_t (&private_key)[P], uint8_t (&public_key)[Q],
                     ec_workspace& workspace, ec_execution& execution) noexcept
{
  return ec_generate_key_pair(curve, buffer{private_key, P}, buffer{public_key, Q}, workspace,
                              execution);
}
#endif
#if TC_EC_VALIDATE_MASK
/** Validate an uncompressed public key (SEC 1 section 3.2.2.1, SP 800-56A Rev. 3 section
 * 5.6.2.3.3). The coordinates must be below p and satisfy the curve equation. */
TC_CPP_NODISCARD inline ec_result ec_validate_public_key(ec_curve curve, bytes public_key,
                                                         ec_workspace& workspace,
                                                         TC_work_budget& work) noexcept
{
  return ::TC_EC_validate_public_key(curve, public_key, &workspace, &work);
}
#endif
#if TC_EC_ECDH_MASK
/** ECC CDH primitive (SP 800-56A Rev. 3 section 5.7.1.2). */
TC_CPP_NODISCARD inline ec_result ecdh(ec_curve curve, bytes private_key, bytes peer_public_key,
                                       buffer shared_secret, ec_workspace& workspace,
                                       TC_work_budget& work) noexcept
{
  return ::TC_ECDH(curve, private_key, peer_public_key, shared_secret, &workspace, &work);
}
/** Derive the shared secret from the private scalar and peer point. Apply the protocol's key
 * derivation before use. */
template <size_t N>
TC_CPP_NODISCARD inline ec_result ecdh(ec_curve curve, bytes private_key, bytes peer_public_key,
                                       uint8_t (&shared_secret)[N], ec_workspace& workspace,
                                       TC_work_budget& work) noexcept
{
  return ecdh(curve, private_key, peer_public_key, buffer{shared_secret, N}, workspace, work);
}
#endif
#if TC_EC_VERIFY_MASK
/** Verify an ECDSA signature over a precomputed digest (FIPS 186-5 section 6.4.2). Convert
 * DER signatures to r || s first. */
TC_CPP_NODISCARD inline ec_result ecdsa_verify_digest(ec_curve curve, bytes public_key,
                                                      bytes digest, bytes signature,
                                                      ecdsa_workspace& workspace,
                                                      TC_work_budget& work) noexcept
{
  return ::TC_ECDSA_verify_digest(curve, public_key, digest, signature, &workspace, &work);
}
#endif
#if TC_EC_SIGN_RFC6979_MASK
/** Sign with the deterministic nonce generation procedure from RFC 6979 section 3.2.
 * options.hash identifies the hash that produced digest, whose length must match that hash.
 * candidate_attempts bounds the RFC 6979 retry sequence for the negligible r = 0, s = 0, or
 * out-of-range cases. */
TC_CPP_NODISCARD inline ec_result ecdsa_sign_digest(ec_curve curve, bytes private_key,
                                                    bytes public_key, bytes digest,
                                                    buffer signature, ecdsa_workspace& workspace,
                                                    const ecdsa_sign_options& options,
                                                    TC_work_budget& work) noexcept
{
  return ::TC_ECDSA_sign_digest(curve, &options, private_key, public_key, digest, signature,
                                &workspace, &work);
}
/** Sign an existing digest on the selected curve within the work budget. */
template <size_t N>
TC_CPP_NODISCARD inline ec_result
ecdsa_sign_digest(ec_curve curve, bytes private_key, bytes public_key, bytes digest,
                  uint8_t (&signature)[N], ecdsa_workspace& workspace,
                  const ecdsa_sign_options& options, TC_work_budget& work) noexcept
{
  return ecdsa_sign_digest(curve, private_key, public_key, digest, buffer{signature, N}, workspace,
                           options, work);
}
#endif
#if TC_EC_SIGN_RANDOM_MASK
/** Sign a precomputed digest with private scalar d and an externally generated nonce (FIPS
 * 186-5 section 6.4.1). public_key is the matching SEC 1 key. */
TC_CPP_NODISCARD inline ec_result
ecdsa_sign_digest_external_random(ec_curve curve, bytes private_key, bytes public_key, bytes digest,
                                  buffer signature, ecdsa_workspace& workspace,
                                  ec_execution& execution) noexcept
{
  return ::TC_ECDSA_sign_digest_external_random(curve, private_key, public_key, digest, signature,
                                                &workspace, &execution);
}
/** Sign a digest using the supplied entropy source. Bound attempts and check the result
 * before using the signature. */
template <size_t N>
TC_CPP_NODISCARD inline ec_result
ecdsa_sign_digest_external_random(ec_curve curve, bytes private_key, bytes public_key, bytes digest,
                                  uint8_t (&signature)[N], ecdsa_workspace& workspace,
                                  ec_execution& execution) noexcept
{
  return ecdsa_sign_digest_external_random(curve, private_key, public_key, digest,
                                           buffer{signature, N}, workspace, execution);
}
#endif
} // namespace tiny_crypto
#endif
#endif
