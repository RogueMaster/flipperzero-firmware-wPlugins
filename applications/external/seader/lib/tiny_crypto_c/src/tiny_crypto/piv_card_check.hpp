/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* The composed card check for piv_card_check.h.
 * Contracts, statuses and lifetimes follow the C header. Conventions:
 * docs/cpp.md. Library-wide contracts: docs/api.md. */
#ifndef TINY_CRYPTO_PIV_CARD_CHECK_HPP_
#define TINY_CRYPTO_PIV_CARD_CHECK_HPP_

#ifndef __cplusplus
#error Do not include piv_card_check.hpp in a C project, include piv_card_check.h instead
#endif

#include <tiny_crypto/common.hpp>
#include <tiny_crypto/piv_card_check.h>
#include <tiny_crypto/piv_command.hpp>

#if TC_PIV_NEEDS_CARD_REPORT || TC_PIV_NEEDS_CARD_CRL_TARGETS ||                                   \
    TC_PIV_NEEDS_CARD_CERTIFICATE_VALIDATION
namespace tiny_crypto {

#if TC_PIV_NEEDS_CARD_CHUID_PROFILE
/** Choose the CHUID profile for a particular application and card. */
TC_CPP_NODISCARD inline result piv_card_chuid_profile(::TC_PIV_application_id application,
                                                      ::TC_PIV_card_profile card,
                                                      ::TC_PIV_CHUID_profile piv_profile,
                                                      ::TC_PIV_CHUID_profile& out) noexcept
{
  return ::TC_PIV_card_chuid_profile(application, card, piv_profile, &out);
}
#endif

#if TC_PIV_NEEDS_CARD_CRL_TARGETS
/** Collect the inventory's CRL targets into caller-owned storage. */
template <size_t N>
TC_CPP_NODISCARD inline ::TC_PIV_result
piv_card_crl_targets(const ::TC_PIV_inventory& inventory, const ::TC_TLV_limits& limits,
                     ::TC_PIV_crl_target_workspace& scratch, size_t& work,
                     ::TC_X509_crl_target (&targets)[N], size_t& count) noexcept
{
  return ::TC_PIV_card_crl_targets(&inventory, &limits, &scratch, &work, targets, N, &count);
}

#endif

#if TC_PIV_NEEDS_CARD_REPORT
typedef ::TC_PIV_check_outcome piv_check_outcome;
typedef ::TC_PIV_check_kind piv_check_kind;
typedef ::TC_PIV_check_reason piv_check_reason;
typedef ::TC_PIV_check piv_check;
typedef ::TC_PIV_check_requirement piv_check_requirement;
typedef ::TC_PIV_card_report piv_card_report;
/** TC_PIV_card_report_find. */
TC_CPP_NODISCARD inline const piv_check*
piv_card_report_find(const piv_card_report& report,
                     const piv_check_requirement& requirement) noexcept
{
  return ::TC_PIV_card_report_find(&report, &requirement);
}

/** TC_PIV_card_report_accepts. */
TC_CPP_NODISCARD inline bool piv_card_report_accepts(const piv_card_report& report,
                                                     const piv_check_requirement* required,
                                                     size_t count) noexcept
{
  return ::TC_PIV_card_report_accepts(&report, required, count) != 0;
}

/** TC_PIV_card_report_accepts over an array of requirements. */
template <size_t N>
TC_CPP_NODISCARD inline bool
piv_card_report_accepts(const piv_card_report& report,
                        const piv_check_requirement (&required)[N]) noexcept
{
  return ::TC_PIV_card_report_accepts(&report, required, N) != 0;
}

#endif

#if TC_ENABLE_PIV_CARD_CHECK
typedef ::TC_PIV_card_check_ocsp piv_card_check_ocsp;
typedef ::TC_PIV_card_check_request piv_card_check_request;
typedef ::TC_PIV_card_check_workspace piv_card_check_workspace;

/** TC_PIV_card_check. */
TC_CPP_NODISCARD inline piv_result piv_card_check(const piv_card_check_request& request,
                                                  piv_card_check_workspace& workspace, size_t& work,
                                                  piv_card_report& out) noexcept
{
  return ::TC_PIV_card_check(&request, &workspace, &work, &out);
}

#endif

#if TC_PIV_NEEDS_CARD_CERTIFICATE_VALIDATION
typedef ::TC_PIV_card_certificate_request piv_card_certificate_request;
typedef ::TC_PIV_card_certificate_report piv_card_certificate_result;

/** TC_PIV_card_certificate_validate. */
TC_CPP_NODISCARD inline credential_status
piv_card_certificate_validate(const piv_card_certificate_request& request,
                              const TC_validation_context& context, size_t& work,
                              piv_card_certificate_result& out) noexcept
{
  return ::TC_PIV_card_certificate_validate(&request, &context, &work, &out);
}

#if TC_X509_NEEDS_OCSP_VERIFY
typedef ::TC_PIV_card_certificate_ocsp piv_card_certificate_ocsp;

/** TC_PIV_card_certificate_validate_with_ocsp. */
TC_CPP_NODISCARD inline credential_status piv_card_certificate_validate_with_ocsp(
    const piv_card_certificate_request& request, const TC_validation_context& context,
    const piv_card_certificate_ocsp& ocsp, size_t& work, piv_card_certificate_result& out) noexcept
{
  return ::TC_PIV_card_certificate_validate_with_ocsp(&request, &context, &ocsp, &work, &out);
}
#endif

#endif

#if TC_ENABLE_PIV_CARD_CHECK && TC_ENABLE_PIV_KEY_PROOF
typedef ::TC_PIV_card_proof_request piv_card_proof_request;

/** TC_PIV_card_prove_keys on a PIVLink. */
TC_CPP_NODISCARD inline piv_result piv_card_prove_keys(PIVLink& link,
                                                       const piv_card_proof_request& request,
                                                       TC_PIV_key_proof_workspace& workspace,
                                                       TC_work_budget& work,
                                                       piv_card_report& report) noexcept
{
  return ::TC_PIV_card_prove_keys(link.native(), &request, &workspace, &work, &report);
}
#endif
} // namespace tiny_crypto
#endif
#endif
