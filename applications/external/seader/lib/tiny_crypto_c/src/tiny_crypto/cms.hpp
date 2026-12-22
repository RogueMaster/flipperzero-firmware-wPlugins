/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* CMS readers, signatures, paths and credential validation.
 * Contracts and storage lifetimes: docs/api.md and docs/cpp-cms.md. */
#ifndef TINY_CRYPTO_CMS_HPP_
#define TINY_CRYPTO_CMS_HPP_
#ifndef __cplusplus
#error Do not include cms.hpp in a C project, include cms.h instead
#endif

#include <tiny_crypto/common.hpp>
#if TC_CMS_NEEDS_READERS
#include <tiny_crypto/cms.h>
#endif
#if TC_CMS_NEEDS_SIGNER_PATH
#include <tiny_crypto/cms_validation.h>
#endif
#if TC_VALIDATION_NEEDS_WORKSPACE
#include <tiny_crypto/validation.h>
#endif
#if TC_ENABLE_CREDENTIAL
#include <tiny_crypto/credential.h>
#endif

namespace tiny_crypto {
namespace cms {
#if TC_CMS_NEEDS_VERIFY_CONTENT
/** Hash an encoded OCTET STRING without requiring a SignedData reader. */
TC_CPP_NODISCARD inline result content_digest(bytes encoded, ::TC_hash_algorithm algorithm,
                                              const ::TC_TLV_limits& limits, ::TC_TLV_frames frames,
                                              size_t& work, buffer digest) noexcept
{
  return ::TC_CMS_content_digest(encoded, algorithm, &limits, frames, &work, digest);
}
#endif

#if TC_CMS_EXPOSE_SIGNED_DATA || TC_CMS_EXPOSE_SIGNERS || TC_CMS_EXPOSE_ATTRIBUTES
/** Keep one encoding policy and work budget across a message. The reader
 * copies the policy and limits, borrows the frame array and work counter,
 * and returns views of the caller's original encoding. */
class Reader {
public:
  Reader(const ::TC_CMS_verification_policy& policy, const ::TC_TLV_limits& limits,
         ::TC_TLV_frames frames, size_t& work) noexcept
      : policy_(policy), limits_(limits), frames_(frames), work_(work)
  {}

#if TC_CMS_EXPOSE_SIGNED_DATA
  /** Read a complete ContentInfo. Verify its signer and trust separately. */
  TC_CPP_NODISCARD result read_signed_data(bytes encoded, ::TC_CMS_signed_data& out) noexcept
  {
    return ::TC_CMS_signed_data_read(encoded, &policy_, &limits_, frames_, &work_, &out);
  }
#endif

#if TC_CMS_EXPOSE_SIGNERS
  /** Read a single encoded SignerInfo. */
  TC_CPP_NODISCARD result read_signer_info(bytes encoded, ::TC_CMS_signer_info& out) noexcept
  {
    return ::TC_CMS_signer_info_read(encoded, &policy_, &limits_, frames_, &work_, &out);
  }

  /** Pass the complete signerInfos SET. Keep its bytes stable during iteration. */
  TC_CPP_NODISCARD result init_signers(bytes encoded, ::TC_TLV_reader& out) noexcept
  {
    return ::TC_CMS_signers_init(encoded, &policy_, &limits_, frames_, &work_, &out);
  }

  /** TC_TLV_END leaves the cursor, output and budget unchanged. */
  TC_CPP_NODISCARD result next_signer(::TC_TLV_reader& cursor, ::TC_CMS_signer_info& out) noexcept
  {
    return ::TC_CMS_signer_next(&cursor, frames_, &work_, &out);
  }
#endif

#if TC_CMS_EXPOSE_ATTRIBUTES
  /** Preserve the original signature input spans returned by the reader. */
  TC_CPP_NODISCARD result read_signed_attributes(bytes encoded,
                                                 ::TC_CMS_signed_attributes& out) noexcept
  {
    return ::TC_CMS_signed_attributes_read(encoded, &policy_, &limits_, frames_, &work_, &out);
  }
#endif

#if TC_CMS_EXPOSE_DIGEST_ALGORITHMS
  /** Check the signer's digest algorithm against SignedData.digestAlgorithms. */
  TC_CPP_NODISCARD result check_digest_algorithm(const ::TC_CMS_signed_data& data,
                                                 const ::TC_DER_algorithm& algorithm,
                                                 ::TC_hash_algorithm& out) noexcept
  {
    return ::TC_CMS_digest_algorithms_check(&data, &algorithm, &limits_, frames_, &work_, &out);
  }
#endif

#if TC_CMS_NEEDS_VERIFY_CONTENT
  /** Pass the entire embedded OCTET STRING. Only its content bytes are hashed. */
  TC_CPP_NODISCARD result content_digest(bytes encoded, ::TC_hash_algorithm algorithm,
                                         buffer digest) noexcept
  {
    return cms::content_digest(encoded, algorithm, limits_, frames_, work_, digest);
  }
#endif

private:
  ::TC_CMS_verification_policy policy_;
  ::TC_TLV_limits limits_;
  ::TC_TLV_frames frames_;
  size_t& work_;
};
#endif

#if TC_CMS_EXPOSE_ATTRIBUTES
/** On OK, matched distinguishes a matching type and digest from a mismatch. */
TC_CPP_NODISCARD inline result check_content_digest(const ::TC_CMS_signed_attributes& attributes,
                                                    bytes expected_type,
                                                    ::TC_hash_algorithm algorithm, bytes digest,
                                                    size_t& work, int& matched) noexcept
{
  return ::TC_CMS_content_digest_check(&attributes, expected_type, algorithm, digest, &work,
                                       &matched);
}
#endif

#if TC_CMS_NEEDS_VERIFY_DIGEST
/** Verify the signature and content binding under the supplied key. */
TC_CPP_NODISCARD inline ::TC_X509_signature_result
verify_digest(const ::TC_CMS_signer_verify_request& request, bytes digest,
              const ::TC_CMS_signature_workspace& scratch, size_t& work) noexcept
{
  return ::TC_CMS_signer_verify_digest(&request, digest, &scratch, &work);
}
#endif
#if TC_CMS_NEEDS_VERIFY_CONTENT
/** Choose raw application bytes or a complete embedded OCTET STRING explicitly. */
TC_CPP_NODISCARD inline ::TC_X509_signature_result
verify_content(const ::TC_CMS_signer_verify_request& request, bytes content,
               ::TC_CMS_content_encoding encoding, const ::TC_CMS_signature_workspace& scratch,
               size_t& work) noexcept
{
  return ::TC_CMS_signer_verify_content(&request, content, encoding, &scratch, &work);
}
#endif

#if TC_ENABLE_CMS_VALIDATION || TC_ENABLE_CMS_SIGNER_PATH
/** Build the selected signer's path from a parsed SignerInfo and digest.
 * Keep the source, message and path scratch stable while using the report. */
TC_CPP_NODISCARD inline ::TC_X509_path_status
build_signer_path(const ::TC_CMS_signer_path_request& request, const ::TC_X509_store_source& source,
                  const ::TC_CMS_path_options& options, const ::TC_CMS_path_workspace& scratch,
                  size_t& work, ::TC_X509_search_report& out) noexcept
{
  return ::TC_CMS_signer_path_build(&request, &source, &options, &scratch, &work, &out);
}
#endif
#if TC_ENABLE_CMS_VALIDATION || TC_ENABLE_CMS_SIGNED_DATA_PATH
/** Parse the envelope, check the content and build the selected signer's path. */
TC_CPP_NODISCARD inline ::TC_X509_path_status
build_signed_data_path(const ::TC_CMS_validation_request& request,
                       const ::TC_X509_store_source& source, const ::TC_CMS_path_options& options,
                       const ::TC_CMS_path_workspace& scratch, size_t& work,
                       ::TC_X509_search_report& out) noexcept
{
  return ::TC_CMS_signed_data_path_build(&request, &source, &options, &scratch, &work, &out);
}
#endif
#if TC_ENABLE_CMS_VALIDATION
/** Check the signer path and CRL evidence with separate signer policies. */
TC_CPP_NODISCARD inline credential_status
validate_credential(const ::TC_CMS_validation_request& request,
                    const ::TC_X509_store_source& source, const ::TC_CMS_path_options& options,
                    const ::TC_CMS_revocation_policy& revocation,
                    const ::TC_CMS_credential_workspace& scratch, size_t& work) noexcept
{
  return ::TC_CMS_credential_validate(&request, &source, &options, &revocation, &scratch, &work);
}
#endif
} // namespace cms

namespace validation {
#if TC_VALIDATION_NEEDS_WORKSPACE
/** Presets select storage capacity. Trust and algorithm choices belong to the context. */
TC_CPP_NODISCARD inline result init_capacity(::TC_validation_profile profile,
                                             ::TC_validation_capacity& out) noexcept
{
  return ::TC_validation_capacity_init(profile, &out);
}

/** Return the byte alignment that TC_validation_workspace_init requires of the arena. An
 * array of TC_validation_storage meets it. */
TC_CPP_NODISCARD inline size_t workspace_alignment() noexcept
{
  return ::TC_validation_workspace_alignment();
}

/** Includes padding between the arena's arrays. */
TC_CPP_NODISCARD inline result workspace_size(const ::TC_validation_capacity& capacity,
                                              size_t& bytes_required) noexcept
{
  return ::TC_validation_workspace_size(&capacity, &bytes_required);
}

/** The credential descriptor points into this object. Keep it at a stable
 * address and use its caller-owned arena for one validation at a time. */
class Workspace {
public:
  Workspace() noexcept : native_{}
  {}
  Workspace(const Workspace&) = delete;
  Workspace& operator=(const Workspace&) = delete;

  /** Only success replaces the descriptor. Retire bound contexts before reuse. */
  TC_CPP_NODISCARD result init(const ::TC_validation_capacity& capacity, buffer arena) noexcept
  {
    return ::TC_validation_workspace_init(&capacity, arena, &native_);
  }

  /** Set up the CMS workspace with caller-owned storage. Keep the buffers alive for the full
   * operation. */
  template <size_t N>
  TC_CPP_NODISCARD result init(const ::TC_validation_capacity& capacity,
                               ::TC_validation_storage (&storage)[N]) noexcept
  {
    return init(capacity, {reinterpret_cast<uint8_t*>(storage), sizeof storage});
  }

  /** Borrow the initialized descriptor for lower-level path or credential calls. */
  TC_CPP_NODISCARD const ::TC_CMS_credential_workspace& credential() const& noexcept
  {
    return native_.credential;
  }
  const ::TC_CMS_credential_workspace& credential() const&& = delete;

private:
  ::TC_validation_workspace native_;
};
#endif

#if TC_ENABLE_CMS_VALIDATION
/** Replace the CRL and CMS exceptions before binding the context. Omit the
 * flags to select strict validation. Unknown flags leave options unchanged. */
TC_CPP_NODISCARD inline result set_compatibility(::TC_validation_options& options,
                                                 uint32_t compatibility = TC_COMPAT_STRICT) noexcept
{
  return ::TC_validation_options_set_compatibility(&options, compatibility);
}

/** Borrow options, trust sources and either Workspace::credential() or a
 * descriptor for individually placed scratch arrays. Keep all alive and stable. */
TC_CPP_NODISCARD inline result init_context(const ::TC_validation_trust& trust,
                                            const ::TC_validation_options& options,
                                            const ::TC_CMS_credential_workspace& scratch,
                                            ::TC_validation_context& out) noexcept
{
  return ::TC_validation_context_init(&trust, &options, &scratch, &out);
}
inline result init_context(const ::TC_validation_trust&, const ::TC_validation_options&&,
                           const ::TC_CMS_credential_workspace&, ::TC_validation_context&) = delete;
inline result init_context(const ::TC_validation_trust&, const ::TC_validation_options&,
                           const ::TC_CMS_credential_workspace&&,
                           ::TC_validation_context&) = delete;

/** On VALID, inspect revocation_checked before accepting partial CRL evidence. */
TC_CPP_NODISCARD inline credential_status validate_cms(const ::TC_CMS_validation_request& request,
                                                       const ::TC_validation_context& context,
                                                       size_t& work,
                                                       uint8_t& revocation_checked) noexcept
{
  return ::TC_CMS_validate(&request, &context, &work, &revocation_checked);
}

/** The validated certificate borrows encoded and survives scratch reuse. */
TC_CPP_NODISCARD inline credential_status
validate_certificate(bytes encoded, const ::TC_validation_context& context, size_t& work,
                     ::TC_X509_validation_report& out) noexcept
{
  return ::TC_X509_validate(encoded, &context, &work, &out);
}
#endif

#if TC_ENABLE_CREDENTIAL
/** Validate the signed CHUID and its binding to the selected card profile. */
TC_CPP_NODISCARD inline credential_status
validate_chuid(const ::TC_PIV_CHUID_validation_request& request,
               const ::TC_validation_context& context, size_t& work,
               ::TC_PIV_CHUID_report& out) noexcept
{
  return ::TC_PIV_CHUID_validate(&request, &context, &work, &out);
}

/** Validate a signed CBEFF record under the supplied credential policy. */
TC_CPP_NODISCARD inline credential_status
validate_biometric(const ::TC_PIV_biometric_validation_request& request,
                   const ::TC_validation_context& context, size_t& work,
                   ::TC_PIV_biometric_report& out) noexcept
{
  return ::TC_PIV_biometric_validate(&request, &context, &work, &out);
}

/** Authenticate the Security Object and check the supplied inventory. */
TC_CPP_NODISCARD inline credential_status
validate_security(const ::TC_PIV_security_validation_request& request,
                  const ::TC_validation_context& context,
                  const ::TC_PIV_security_validation_workspace& scratch, size_t& work,
                  ::TC_PIV_security_report& out) noexcept
{
  return ::TC_PIV_security_validate(&request, &context, &scratch, &work, &out);
}

#if TC_ENABLE_TWIC
/** Requires container 3002 from an accepted inventory for the same profile and time. */
TC_CPP_NODISCARD inline credential_status
validate_unsigned_chuid(const ::TC_TWIC_unsigned_CHUID_validation_request& request,
                        const ::TC_validation_context& context, size_t& work) noexcept
{
  return ::TC_TWIC_unsigned_CHUID_validate(&request, &context, &work);
}
#endif

/** Apply the card profile's content-signing purpose to the signer certificate. */
TC_CPP_NODISCARD inline credential_status
validate_content_signer(bytes certificate, ::TC_PIV_card_profile profile,
                        const ::TC_validation_context& context, size_t& work,
                        ::TC_X509_validation_report& out) noexcept
{
  return ::TC_PIV_content_signer_validate(certificate, profile, &context, &work, &out);
}

#if TC_ENABLE_PIV_CVC
/** Validate the card-verifiable certificate chain. Confirm session keys separately. */
TC_CPP_NODISCARD inline credential_status
validate_cvc(const ::TC_PIV_CVC_validation_request& request, const ::TC_validation_context& context,
             ::TC_EC_workspace& point, size_t& work, ::TC_PIV_CVC& out) noexcept
{
  return ::TC_PIV_CVC_validate(&request, &context, &point, &work, &out);
}
#endif
#endif
} // namespace validation
} // namespace tiny_crypto
#endif
