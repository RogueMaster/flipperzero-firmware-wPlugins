/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Path-relevant certificate extensions: one summary per certificate and the
 * usage and critical-extension pass that reads it (RFC 5280 section 6.1). */
#include <tiny_crypto/x509.h>
#include "pki_internal.h"
#include "der_internal.h"
#if TC_X509_NEEDS_PATH
#include "x509_path_internal.h"
#include "pki_extensions_internal.h"
#include "internal.h"

#if TC_SCP_ENABLE_11
#include "pki_names_internal.h"
#include "scp11_internal.h"
#endif

/* Map an id-ce extension number to its summary slot. Extensions outside the
 * summary map to -1. */
static int summary_slot(unsigned id)
{
  switch (id) {
  case TC_PKI_EXT_KEY_USAGE:
    return TC_X509_SUMMARY_KEY_USAGE;
  case TC_PKI_EXT_SUBJECT_ALT_NAME:
    return TC_X509_SUMMARY_SUBJECT_ALT_NAME;
  case TC_PKI_EXT_BASIC_CONSTRAINTS:
    return TC_X509_SUMMARY_BASIC_CONSTRAINTS;
  case TC_PKI_EXT_NAME_CONSTRAINTS:
    return TC_X509_SUMMARY_NAME_CONSTRAINTS;
  case TC_PKI_EXT_CERTIFICATE_POLICIES:
    return TC_X509_SUMMARY_POLICIES;
  case TC_PKI_EXT_POLICY_MAPPINGS:
    return TC_X509_SUMMARY_POLICY_MAPPINGS;
  case TC_PKI_EXT_POLICY_CONSTRAINTS:
    return TC_X509_SUMMARY_POLICY_CONSTRAINTS;
  case TC_PKI_EXT_EXTENDED_KEY_USAGE:
    return TC_X509_SUMMARY_EXTENDED_KEY_USAGE;
  case TC_PKI_EXT_INHIBIT_ANY_POLICY:
    return TC_X509_SUMMARY_INHIBIT_ANY;
  default:
    return -1;
  }
}

/* Decode the fixed-form values every pass needs. Other values stay as spans. */
static TC_TLV_result summary_decode(TC_X509_extension_summary* summary, int slot, TC_bytes value,
                                    const TC_TLV_limits* limits)
{
  switch (slot) {
  case TC_X509_SUMMARY_BASIC_CONSTRAINTS:
    return tc_x509_basic_constraints_read(value, limits, &summary->basic);
  case TC_X509_SUMMARY_KEY_USAGE:
    return tc_x509_key_usage_read(value, limits, &summary->key_usage);
  case TC_X509_SUMMARY_POLICY_CONSTRAINTS:
    return tc_x509_policy_constraints_read(value, limits, &summary->policy_constraints);
  case TC_X509_SUMMARY_INHIBIT_ANY:
    return tc_der_uint32(value, &summary->inhibit_any);
  default:
    return TC_TLV_OK;
  }
}

static TC_TLV_result summary_fill(const TC_X509_certificate* certificate,
                                  const TC_TLV_limits* limits, size_t* work,
                                  TC_X509_extension_summary* out)
{
  TC_TLV_reader reader;
  TC_X509_extension extension;
  TC_TLV_result result = tc_pki_extensions_init(&reader, certificate, limits, work);
  if (result != TC_TLV_OK)
    return result;
  while ((result = tc_pki_extension_next(&reader, work, &extension)) == TC_TLV_OK) {
    const int slot = summary_slot(tc_pki_extension_id(&extension));
    if (slot < 0) {
      if (extension.critical)
        out->unknown_critical = 1;
      continue;
    }
    if (tc_x509_summary_has(out, (unsigned)slot))
      return TC_TLV_INVALID;
    out->present |= (uint16_t)(1u << slot);
    if (extension.critical)
      out->critical |= (uint16_t)(1u << slot);
    if (slot < TC_X509_EXTENSION_SUMMARY_VALUES)
      out->values[slot] = extension.value;
    result = summary_decode(out, slot, extension.value, limits);
    if (result != TC_TLV_OK)
      return result;
  }
  return result == TC_TLV_END ? TC_TLV_OK : result;
}

TC_TLV_result tc_x509_extensions_summarize(const TC_X509_certificate* certificate,
                                           const TC_TLV_limits* limits, size_t* work,
                                           TC_X509_extension_summary* out)
{
  /* The summary is filled in place to keep it off the stack, so a failure
   * wipes the partial result. */
  memset(out, 0, sizeof *out);
  const TC_TLV_result result = summary_fill(certificate, limits, work, out);
  if (result != TC_TLV_OK) {
    memset(out, 0, sizeof *out);
    return result;
  }
  out->ready = 1;
  return TC_TLV_OK;
}

/* An EKU permits the requested purpose, or anyExtendedKeyUsage unless inhibited. */
static TC_TLV_result extended_key_usage_permits(TC_bytes value, const tc_x509_path_usage* usage,
                                                const tc_x509_extension_workspace* workspace,
                                                const TC_TLV_limits* limits, size_t* work,
                                                int* permitted)
{
  static const uint8_t any_eku[] = {0x55, 0x1d, TC_PKI_EXT_EXTENDED_KEY_USAGE, 0};
  size_t i, count;
  TC_TLV_result result;
  *permitted = !usage->purpose.length;
  if (tc_pki_work_charge(work, value.length) != TC_TLV_OK)
    return TC_TLV_LIMIT;
  result = tc_x509_extended_key_usage_read(value, limits, workspace->oids, workspace->oid_capacity,
                                           &count);
  if (result != TC_TLV_OK)
    return result;
  for (i = 0; i < count; ++i) {
    const TC_bytes oid = workspace->oids[i];
    if (tc_pki_work_charge(work, oid.length) != TC_TLV_OK)
      return TC_TLV_LIMIT;
    if ((!usage->inhibit_any_purpose && tc_pki_equal(oid, (TC_bytes){any_eku, sizeof any_eku})) ||
        tc_pki_equal(oid, usage->purpose))
      *permitted = 1;
  }
  return TC_TLV_OK;
}

#if TC_SCP_ENABLE_11
static TC_TLV_result scp11_sd_subject(TC_bytes subject, const TC_TLV_limits* limits, size_t* work)
{
  static const uint8_t serial_number[] = {0x55, 0x04, 0x05};
  const TC_bytes serial_oid = {serial_number, sizeof serial_number};
  TC_TLV_reader name, attributes;
  TC_bytes rdn;
  TC_X509_name_attribute attribute;
  int has_sdin = 0;
  if (tc_pki_work_charge(work, subject.length) != TC_TLV_OK)
    return TC_TLV_LIMIT;
  TC_TLV_result result = tc_x509_name_init(&name, subject, limits);
  if (result != TC_TLV_OK)
    return result;
  while ((result = tc_x509_rdn_next(&name, &rdn)) == TC_TLV_OK) {
    result = tc_tlv_reader_init(&attributes, rdn, TC_TLV_DER, limits);
    if (result != TC_TLV_OK)
      return result;
    while ((result = tc_x509_name_next_attribute(&attributes, work, &attribute, NULL)) ==
           TC_TLV_OK) {
      if (!tc_pki_equal(attribute.oid, serial_oid))
        continue;
      /* SCP11 Table 6-8 encodes SDIN octets as a hex PrintableString.
       * RFC 5280 Appendix A.1 bounds this Name attribute to 64 characters. */
      TC_TLV_element value;
      result = tc_tlv_read_definite(attribute.value, TC_TLV_DER, limits, &value);
      if (result != TC_TLV_OK)
        return result;
      if (!tc_tlv_tag_is(&value, 0x13) || !value.value.length || value.value.length > 64 ||
          (value.value.length & 1u))
        return TC_TLV_INVALID;
      for (size_t i = 0; i < value.value.length; ++i) {
        const uint8_t digit = value.value.data[i];
        if (!(digit >= '0' && digit <= '9') && !(digit >= 'A' && digit <= 'F') &&
            !(digit >= 'a' && digit <= 'f'))
          return TC_TLV_INVALID;
      }
      has_sdin = 1;
    }
    if (result != TC_TLV_END)
      return result;
  }
  if (result != TC_TLV_END)
    return result;
  return has_sdin ? TC_TLV_OK : TC_TLV_INVALID;
}

static TC_TLV_result scp11_path_role(const TC_X509_certificate* certificate,
                                     const TC_X509_extension_summary* extensions,
                                     const TC_TLV_limits* limits, size_t* work, unsigned peer,
                                     int leaf)
{
  static const uint8_t prefix[] = {0x2a, 0x86, 0x48, 0x86, 0xfc, 0x6b, 0x64, 0, 0x0a, 2, 1};
  const int oce = peer == TC_X509_PATH_SCP11_OCE;
  const uint8_t role = leaf ? (oce ? 0 : 10) : (oce ? 40 : 50);
  TC_X509_policy_reader reader;
  TC_X509_policy policy;
  TC_bytes seen;
  if (certificate->public_key.type != TC_KEY_EC ||
      !tc_x509_summary_critical(extensions, TC_X509_SUMMARY_KEY_USAGE) ||
      !tc_x509_summary_critical(extensions, TC_X509_SUMMARY_POLICIES))
    return TC_TLV_INVALID;
  if (leaf) {
    if (extensions->basic.ca || extensions->key_usage != TC_KEY_USAGE_KEY_AGREEMENT)
      return TC_TLV_INVALID;
  } else if (!extensions->basic.ca ||
             !tc_x509_summary_critical(extensions, TC_X509_SUMMARY_BASIC_CONSTRAINTS) ||
             !(extensions->key_usage & TC_KEY_USAGE_CERT_SIGN) ||
             (extensions->key_usage & ~(TC_KEY_USAGE_CERT_SIGN | TC_KEY_USAGE_CRL_SIGN))) {
    return TC_TLV_INVALID;
  }

  const TC_bytes encoded = extensions->values[TC_X509_SUMMARY_POLICIES];
  if (tc_pki_work_charge(work, encoded.length) != TC_TLV_OK)
    return TC_TLV_LIMIT;
  TC_TLV_result result = tc_x509_policies_init(&reader, encoded, limits, &seen, 1);
  if (result != TC_TLV_OK)
    return result;
  result = tc_x509_policy_next(&reader, &policy);
  if (result != TC_TLV_OK)
    return result == TC_TLV_END ? TC_TLV_INVALID : result;
  if (policy.oid.length != sizeof prefix + 1 ||
      memcmp(policy.oid.data, prefix, sizeof prefix) != 0 || policy.oid.data[sizeof prefix] != role)
    return TC_TLV_INVALID;
  /* The profile specifies one role policy on each certificate. */
  if (!tc_pki_end(&reader.reader))
    return TC_TLV_INVALID;
  return leaf && !oce ? scp11_sd_subject(certificate->subject, limits, work) : TC_TLV_OK;
}

static TC_TLV_result scp11_leaf_extensions(const TC_X509_certificate* certificate,
                                           const TC_TLV_limits* limits, size_t* work, unsigned peer)
{
  TC_TLV_reader reader;
  TC_X509_extension extension;
  TC_TLV_result result = tc_pki_extensions_init(&reader, certificate, limits, work);
  if (result != TC_TLV_OK)
    return result;
  while ((result = tc_pki_extension_next(&reader, work, &extension)) == TC_TLV_OK) {
    TC_SCP11_x509_extension parsed;
    if (summary_slot(tc_pki_extension_id(&extension)) >= 0)
      continue;
    result = tc_scp11_x509_extension_parse(extension.oid, extension.critical, extension.value,
                                           &parsed, work);
    if (result == TC_TLV_UNSUPPORTED && !extension.critical)
      continue;
    if (result != TC_TLV_OK)
      return result;
    /* The authorization and subject ID extensions are scoped to OCE leaves. */
    if (peer != TC_X509_PATH_SCP11_OCE)
      return TC_TLV_INVALID;
  }
  return result == TC_TLV_END ? TC_TLV_OK : result;
}
#endif

TC_TLV_result tc_x509_path_extensions(const tc_x509_path_input* input,
                                      const tc_x509_path_usage* usage,
                                      const tc_x509_extension_workspace* workspace, size_t* work,
                                      int* accepted)
{
  const TC_X509_name_constraints unrestricted = {{NULL, 0}, {NULL, 0}};
  size_t i;
  if (!tc_x509_path_source_valid(input) || !usage || !workspace || !work || !accepted ||
      !input->limits || !input->count || (usage->purpose.length && !usage->purpose.data) ||
      (usage->require_extended_key_usage && !usage->purpose.length) ||
      (usage->key_usage & ~(unsigned)TC_KEY_USAGE_ALL) ||
      (workspace->oid_capacity && !workspace->oids))
    return TC_TLV_ARGUMENT;
#if TC_SCP_ENABLE_11
  if (usage->scp11_peer != 0 && usage->scp11_peer != TC_X509_PATH_SCP11_OCE &&
      usage->scp11_peer != TC_X509_PATH_SCP11_SD)
    return TC_TLV_ARGUMENT;
#endif
  if (input->count > input->max_certificates)
    return TC_TLV_LIMIT;
  for (i = 0; i < input->count; ++i) {
    const TC_X509_extension_summary* extensions = NULL;
    const TC_X509_certificate* certificate;
    TC_bytes san = {NULL, 0};
    TC_TLV_result result;
    int valid, has_usage, has_eku, has_constraints;
    result = tc_x509_path_certificate(input, i, work, &certificate);
    if (result == TC_TLV_OK)
      result = tc_x509_path_summary(input, i, workspace->names.names, work, &extensions);
    if (result != TC_TLV_OK)
      return result;
    /* Subject names are checked on every path, including unconstrained ones. */
    if (tc_x509_summary_has(extensions, TC_X509_SUMMARY_SUBJECT_ALT_NAME))
      san = extensions->values[TC_X509_SUMMARY_SUBJECT_ALT_NAME];
    result = tc_x509_certificate_names_check_san(certificate, san, &unrestricted, input->limits,
                                                 &workspace->names, work, &valid);
    if (result != TC_TLV_OK)
      return result;
    if (!valid) {
      *accepted = 0;
      return TC_TLV_OK;
    }
    int unhandled_critical = extensions->unknown_critical;
#if TC_SCP_ENABLE_11
    if (usage->scp11_peer && i + 1 == input->count) {
      result = scp11_leaf_extensions(certificate, input->limits, work, usage->scp11_peer);
      if (result != TC_TLV_OK)
        return result;
      unhandled_critical = 0;
    }
#endif
    if (unhandled_critical)
      return TC_TLV_UNSUPPORTED;
#if TC_SCP_ENABLE_11
    if (usage->scp11_peer) {
      result = scp11_path_role(certificate, extensions, input->limits, work, usage->scp11_peer,
                               i + 1 == input->count);
      if (result != TC_TLV_OK)
        return result;
    }
#endif
    has_usage = tc_x509_summary_has(extensions, TC_X509_SUMMARY_KEY_USAGE);
    has_eku = tc_x509_summary_has(extensions, TC_X509_SUMMARY_EXTENDED_KEY_USAGE);
    has_constraints = tc_x509_summary_has(extensions, TC_X509_SUMMARY_NAME_CONSTRAINTS);
    if (has_eku) {
      int permitted;
      result = extended_key_usage_permits(extensions->values[TC_X509_SUMMARY_EXTENDED_KEY_USAGE],
                                          usage, workspace, input->limits, work, &permitted);
      if (result != TC_TLV_OK)
        return result;
      if (!permitted && (!usage->purpose_target_only || i + 1 == input->count)) {
        *accepted = 0;
        return TC_TLV_OK;
      }
    }
    if (has_constraints) {
      const TC_bytes value = extensions->values[TC_X509_SUMMARY_NAME_CONSTRAINTS];
      TC_X509_name_constraints constraints;
      result = tc_x509_name_constraints_read(value, input->limits, &constraints);
      if (result != TC_TLV_OK)
        return result;
      /* The names pass checked issuer distances. The target's constraints
       * are never applied but must still be supported. */
      if (i + 1 == input->count) {
        result =
            tc_x509_path_constraint_distances(&constraints, input->limits, &workspace->names, work);
        if (result != TC_TLV_OK)
          return result;
      }
    }
    /* nameConstraints and keyCertSign are CA-only (RFC 5280 4.2.1.9, 4.2.1.3). */
    if ((has_constraints || (has_usage && (extensions->key_usage & TC_KEY_USAGE_CERT_SIGN))) &&
        !extensions->basic.ca)
      return TC_TLV_INVALID;
    if (i + 1 == input->count &&
        ((usage->require_key_usage && !has_usage) ||
         (usage->require_extended_key_usage && !has_eku) ||
         (has_usage && (extensions->key_usage & usage->key_usage) != usage->key_usage))) {
      *accepted = 0;
      return TC_TLV_OK;
    }
  }
  *accepted = 1;
  return TC_TLV_OK;
}
#endif
