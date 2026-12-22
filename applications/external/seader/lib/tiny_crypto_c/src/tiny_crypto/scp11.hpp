/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* GlobalPlatform Amendment F handshake and receipt operations.
 * See docs/api.md, docs/scp.md and scp.h for profile and storage contracts. */
#ifndef TINY_CRYPTO_SCP11_HPP_
#define TINY_CRYPTO_SCP11_HPP_
#ifndef __cplusplus
#error Do not include scp11.hpp in a C project, include scp.h instead
#endif
#include <tiny_crypto/scp.hpp>
#if TC_ENABLE_SCP && TC_SCP_ENABLE_11
namespace tiny_crypto {

/** All five buffers must be disjoint and outlive this guard. Use one key
 * set per handshake. Clear wipes the buffers and retains their binding. */
class SCP11SessionKeys {
  TC_SCP11_session_keys keys_{};

public:
  SCP11SessionKeys() noexcept = default;
  SCP11SessionKeys(const SCP11SessionKeys&) = delete;
  SCP11SessionKeys& operator=(const SCP11SessionKeys&) = delete;
  ~SCP11SessionKeys() noexcept
  {
    clear();
  }

  /** Bind five caller buffers to one SCP11 key set and clear their contents.
   * TC_SCP11_AES_WIDTHS selects the accepted key widths. */
  TC_CPP_NODISCARD scp_result init(buffer receipt, buffer encryption, buffer command_mac,
                                   buffer response_mac, buffer data_encryption) noexcept
  {
    if (keys_.receipt.data)
      return TC_SCP_INVALID;
    return ::TC_SCP11_session_keys_init(&keys_, receipt, encryption, command_mac, response_mac,
                                        data_encryption);
  }

  /** Raw agreement yields provisional keys. Verify the transcript before use. */
  TC_CPP_NODISCARD scp_result derive(const TC_SCP11_key_agreement_request& request,
                                     TC_EC_workspace& workspace, TC_work_budget& work,
                                     buffer scratch) noexcept
  {
    return ::TC_SCP11_session_keys_derive(&request, &keys_, &workspace, &work, scratch);
  }
#if TC_SCP11_ENABLE_HOST
  /** On success the verified receipt borrows the command response. */
  TC_CPP_NODISCARD scp_result confirm(const TC_SCP11_configuration& configuration,
                                      const TC_SCP11_host_confirm_request& request,
                                      TC_EC_workspace& workspace, TC_work_budget& work,
                                      buffer scratch, bytes& verified_receipt) noexcept
  {
    return ::TC_SCP11_host_confirm(&configuration, &request, &keys_, &workspace, &work, scratch,
                                   &verified_receipt);
  }
#endif
#if TC_SCP11_ENABLE_CARD
  /** Card keys remain provisional until the first authenticated command. */
  TC_CPP_NODISCARD scp_result reply(const TC_SCP11_configuration& configuration,
                                    const TC_SCP11_card_reply_request& request,
                                    TC_EC_workspace& workspace, TC_work_budget& work,
                                    buffer scratch, TC_SCP11_card_response& response) noexcept
  {
    return ::TC_SCP11_card_reply(&configuration, &request, &keys_, &workspace, &work, scratch,
                                 &response);
  }
#endif
  /** Borrow the bound key set for session initialization. */
  TC_CPP_NODISCARD const TC_SCP11_session_keys& get() const& noexcept
  {
    return keys_;
  }
  const TC_SCP11_session_keys& get() const&& = delete;
  /** Wipe every key buffer while preserving its address and capacity. */
  void clear() noexcept
  {
    ::TC_SCP11_session_keys_clear(&keys_);
  }
};

namespace scp11 {
/** Size the agreement scratch in bytes for the selected variant. */
TC_CPP_NODISCARD inline scp_result
handshake_scratch_size(TC_EC_curve curve, TC_SCP11_variant variant, size_t host_id_length,
                       size_t sin_or_group_length, size_t sdin_length, size_t& required) noexcept
{
  return ::TC_SCP11_handshake_scratch_size(curve, variant, host_id_length, sin_or_group_length,
                                           sdin_length, &required);
}
/** An empty output measures both the command and its leading CRT. */
TC_CPP_NODISCARD inline scp_result encode_command(TC_EC_curve curve,
                                                  const TC_SCP11_auth_parameters& parameters,
                                                  bytes oce_ephemeral_public, buffer output,
                                                  size_t& written, size_t& crt_length) noexcept
{
  return ::TC_SCP11_auth_command_data(curve, &parameters, oce_ephemeral_public, output, &written,
                                      &crt_length);
}
/** The result borrows input. Check curve membership before agreement. */
TC_CPP_NODISCARD inline scp_result parse_command(TC_EC_curve curve, uint8_t key_version,
                                                 bytes input, TC_SCP11_auth_command& out) noexcept
{
  return ::TC_SCP11_auth_command_parse(curve, key_version, input, &out);
}
/** Return the encoded response length for the selected curve. */
TC_CPP_NODISCARD inline size_t response_size(TC_EC_curve curve) noexcept
{
  return ::TC_SCP11_auth_response_size(curve);
}
/** Encode the public point and receipt into separate output storage. */
TC_CPP_NODISCARD inline scp_result encode_response(TC_EC_curve curve, bytes sd_public,
                                                   bytes receipt, buffer output,
                                                   size_t& written) noexcept
{
  return ::TC_SCP11_auth_response_data(curve, sd_public, receipt, output, &written);
}
/** Borrow the exact response fields for receipt verification. */
TC_CPP_NODISCARD inline scp_result parse_response(TC_EC_curve curve, bytes input,
                                                  TC_SCP11_auth_response& out) noexcept
{
  return ::TC_SCP11_auth_response_parse(curve, input, &out);
}
/** Encode the selected identity fields for the KDF. */
TC_CPP_NODISCARD inline scp_result encode_shared_info(const TC_SCP11_auth_parameters& parameters,
                                                      bytes sin_or_group, bytes sdin, buffer output,
                                                      size_t& written) noexcept
{
  return ::TC_SCP11_shared_info_encode(&parameters, sin_or_group, sdin, output, &written);
}
/** Derive the requested key bytes into disjoint storage. */
TC_CPP_NODISCARD inline scp_result x963_sha256(bytes shared_secret, bytes shared_info,
                                               buffer key_data) noexcept
{
  return ::TC_SCP11_x963_sha256(shared_secret, shared_info, key_data);
}
/** Use the original encoded CRT and uncompressed points. */
TC_CPP_NODISCARD inline scp_result receipt(bytes receipt_key, bytes crt_tlv,
                                           bytes oce_ephemeral_public, bytes sd_public,
                                           buffer receipt) noexcept
{
  return ::TC_SCP11_receipt(receipt_key, crt_tlv, oce_ephemeral_public, sd_public, receipt);
}
/** Check the supplied receipt against the exact transcript. */
TC_CPP_NODISCARD inline scp_result verify_receipt(bytes receipt_key, bytes crt_tlv,
                                                  bytes oce_ephemeral_public, bytes sd_public,
                                                  bytes receipt) noexcept
{
  return ::TC_SCP11_receipt_verify(receipt_key, crt_tlv, oce_ephemeral_public, sd_public, receipt);
}
#if TC_EC_VERIFY_MASK
/** Verify the certificate signature using the selected issuer key. */
TC_CPP_NODISCARD inline scp_result verify_signature(bytes encoded, TC_EC_curve issuer_curve,
                                                    TC_hash_algorithm hash, bytes issuer_point,
                                                    TC_ECDSA_workspace& workspace,
                                                    TC_work_budget& work) noexcept
{
  return ::TC_SCP11_gp_certificate_verify_signature(encoded, issuer_curve, hash, issuer_point,
                                                    &workspace, &work);
}
#endif
#if TC_EC_VERIFY_MASK && TC_EC_VALIDATE_MASK
/** The verified leaf borrows the store. Apply revocation policy separately. */
TC_CPP_NODISCARD inline scp_result
authorize_store(bytes encoded, size_t max_certificates, const TC_SCP11_gp_anchor& anchor,
                bytes expected_subject, uint32_t today, TC_ECDSA_workspace& workspace,
                TC_work_budget& work, TC_SCP11_gp_certificate& out) noexcept
{
  return ::TC_SCP11_gp_store_authorize(encoded, max_certificates, &anchor, expected_subject, today,
                                       &workspace, &work, &out);
}
#endif
} // namespace scp11
} // namespace tiny_crypto
#endif
#endif
