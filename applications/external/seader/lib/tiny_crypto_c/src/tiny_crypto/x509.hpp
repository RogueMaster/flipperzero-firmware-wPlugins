/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* Borrowed certificate views and bounded DER readers. Status codes and storage
 * rules follow x509.h. Authentication and trust checks are separate operations.
 * See docs/api.md for the shared result and buffer contracts. */
#ifndef TINY_CRYPTO_X509_HPP_
#define TINY_CRYPTO_X509_HPP_

#ifndef __cplusplus
#error Do not include x509.hpp in a C project, include x509.h instead
#endif

#include <tiny_crypto/common.hpp>
#include <tiny_crypto/x509.h>

namespace tiny_crypto {
namespace x509 {

typedef ::TC_X509_certificate certificate;
typedef ::TC_X509_public_key public_key;
typedef ::TC_X509_time time;
typedef ::TC_X509_workspace workspace;
typedef ::TC_TLV_limits limits;

#if TC_X509_EXPOSE_CERTIFICATE_READ || TC_ENABLE_X509_CRL_EXTENSIONS || TC_X509_NEEDS_CRL_INDEX
/** The descriptor borrows both scratch arrays. Each may be reused after a read. */
template <size_t Depth, size_t Extensions>
TC_CPP_NODISCARD inline workspace make_workspace(::TC_TLV_frame (&frames)[Depth],
                                                 bytes (&oids)[Extensions]) noexcept
{
  return workspace{{frames, Depth}, oids, Extensions};
}
#endif

#if TC_X509_EXPOSE_CERTIFICATE_READ
/** Keep encoded stable while any certificate fields are in use. Only scratch
 * may change on failure. See RFC 5280 section 4.1 for certificate structure. */
TC_CPP_NODISCARD inline result read_certificate(bytes encoded, const limits& bounds,
                                                const workspace& scratch, certificate& out) noexcept
{
  return ::TC_X509_read(encoded, &bounds, &scratch, &out);
}
#endif

#if TC_ENABLE_X509_PUBLIC_KEY && TC_X509_PUBLIC_KEY_TYPES
/** Decode SubjectPublicKeyInfo (RFC 5280 section 4.1.2.7) and classify the key. RSA keys (RFC
 * 3279 section 2.3.1, RFC 4055 section 1.2) need an odd modulus and an odd exponent with 3
 * <= e < n. */
TC_CPP_NODISCARD inline result read_subject_public_key(bytes spki, public_key& out) noexcept
{
  return ::TC_X509_subject_public_key(spki, &out);
}
#endif

#if TC_X509_TIME_SELECTED(VALID_AT)
/** Check the inclusive time interval alone (RFC 5280 section 4.1.2.5). */
TC_CPP_NODISCARD inline result valid_at(const certificate& cert, const time& at,
                                        int& valid) noexcept
{
  return ::TC_X509_valid_at(&cert, &at, &valid);
}
#endif
#if TC_X509_TIME_SELECTED(CHECK)
/** Check the calendar fields independently of certificate validity or the current time. */
TC_CPP_NODISCARD inline result time_check(const time& value) noexcept
{
  return ::TC_X509_time_check(&value);
}
#endif
#if TC_X509_TIME_SELECTED(COMPARE)
/** order receives -1, 0 or 1 as left is before, equal to or after right. */
TC_CPP_NODISCARD inline result time_compare(const time& left, const time& right,
                                            int& order) noexcept
{
  return ::TC_X509_time_compare(&left, &right, &order);
}
#endif
#if TC_X509_TIME_SELECTED(UNIX)
/** Convert to seconds since 1970-01-01T00:00:00Z. Earlier dates give negative values. */
TC_CPP_NODISCARD inline result time_to_unix(const time& value, int64_t& seconds) noexcept
{
  return ::TC_X509_time_to_unix(&value, &seconds);
}
#endif

namespace detail {
/** Failed initialization invalidates the old cursor. Only END establishes
 * that every item was read. */
template <typename State> class Cursor {
  State reader_{};
  bool ready_ = false;

public:
  /** Start a bounded reader. Keep the input encoding alive until the last returned view is no
   * longer needed. */
  template <typename Init, typename... Args>
  TC_CPP_NODISCARD result init(Init start, bytes input, const limits& bounds, Args... args) noexcept
  {
    const result rc = start(&reader_, input, &bounds, args...);
    ready_ = rc == TC_OK;
    return rc;
  }

  /** Advance to the next item. Check the result for end of input before reading the borrowed
   * fields. */
  template <typename Item>
  TC_CPP_NODISCARD result next(result (*read)(State*, Item*), Item& item) noexcept
  {
    return ready_ ? read(&reader_, &item) : TC_TLV_ARGUMENT;
  }
};

/** Copying a simple sequence cursor saves its position. */
template <typename Item, result (*Init)(::TC_TLV_reader*, bytes, const limits*),
          result (*Next)(::TC_TLV_reader*, Item*)>
class SequenceReader {
  Cursor<::TC_TLV_reader> cursor_;

public:
  /** Start a bounded reader. Keep the input encoding alive until the last returned view is no
   * longer needed. */
  TC_CPP_NODISCARD result init(bytes encoded, const limits& bounds) noexcept
  {
    return cursor_.init(Init, encoded, bounds);
  }
  /** Advance to the next item. Check the result for end of input before reading the borrowed
   * fields. */
  TC_CPP_NODISCARD result next(Item& item) noexcept
  {
    return cursor_.next(Next, item);
  }
};
} // namespace detail

#if TC_X509_NAME_SELECTED(DISTINGUISHED_READ)
typedef ::TC_X509_name_attribute name_attribute;
typedef detail::SequenceReader<bytes, ::TC_X509_name_init, ::TC_X509_rdn_next> NameReader;
typedef detail::SequenceReader<name_attribute, ::TC_X509_rdn_attributes_init,
                               ::TC_X509_attribute_next>
    AttributeReader;
#endif

#if TC_X509_NAME_SELECTED(GENERAL_READ) || TC_X509_NAME_SELECTED(GENERAL_CONTENTS_READ)
typedef ::TC_X509_general_name general_name;
/** Keep both the DER and the frame array alive until iteration finishes. */
class GeneralNameReader {
  detail::Cursor<::TC_X509_general_names_reader> cursor_;

public:
  GeneralNameReader() noexcept = default;
  GeneralNameReader(const GeneralNameReader&) = delete;
  GeneralNameReader& operator=(const GeneralNameReader&) = delete;
#if TC_X509_NAME_SELECTED(GENERAL_READ)
  /** Start a bounded reader. Keep the input encoding alive until the last returned view is no
   * longer needed. */
  TC_CPP_NODISCARD result init(bytes encoded, const limits& bounds, ::TC_TLV_frames frames) noexcept
  {
    return cursor_.init(::TC_X509_general_names_init, encoded, bounds, frames);
  }
#endif
#if TC_X509_NAME_SELECTED(GENERAL_CONTENTS_READ)
  /** Start a reader on the contents of the sequence with the outer tag and length removed. */
  TC_CPP_NODISCARD result init_contents(bytes contents, const limits& bounds,
                                        ::TC_TLV_frames frames) noexcept
  {
    return cursor_.init(::TC_X509_general_names_contents_init, contents, bounds, frames);
  }
#endif
  /** Advance to the next item. Check the result for end of input before reading the borrowed
   * fields. */
  TC_CPP_NODISCARD result next(general_name& item) noexcept
  {
    return cursor_.next(::TC_X509_general_name_next, item);
  }
};
#endif

#if TC_X509_NAME_SELECTED(SUBTREE_READ)
typedef ::TC_X509_general_subtree general_subtree;
/** Iterate the permitted or excluded subtrees in an X.509 name constraint. */
class GeneralSubtreeReader {
  detail::Cursor<::TC_X509_general_subtrees_reader> cursor_;

public:
  GeneralSubtreeReader() noexcept = default;
  GeneralSubtreeReader(const GeneralSubtreeReader&) = delete;
  GeneralSubtreeReader& operator=(const GeneralSubtreeReader&) = delete;
  /** Borrow the permitted or excluded contents and the caller's frame array. */
  TC_CPP_NODISCARD result init(bytes contents, const limits& bounds,
                               ::TC_TLV_frames frames) noexcept
  {
    return cursor_.init(::TC_X509_general_subtrees_init, contents, bounds, frames);
  }
  /** Advance to the next item. Check the result for end of input before reading the borrowed
   * fields. */
  TC_CPP_NODISCARD result next(general_subtree& item) noexcept
  {
    return cursor_.next(::TC_X509_general_subtree_next, item);
  }
};
#endif

#if TC_X509_EXT_SELECTED(ITERATE)
typedef ::TC_X509_extension extension;
typedef detail::SequenceReader<extension, ::TC_X509_extensions_init, ::TC_X509_extension_next>
    ExtensionReader;
#endif
#if TC_X509_EXT_SELECTED(POLICY_MAPPINGS)
typedef ::TC_X509_policy_mapping policy_mapping;
typedef detail::SequenceReader<policy_mapping, ::TC_X509_policy_mappings_init,
                               ::TC_X509_policy_mapping_next>
    PolicyMappingReader;
#endif
#if TC_X509_EXT_SELECTED(POLICY_QUALIFIERS)
typedef ::TC_X509_policy_qualifier policy_qualifier;
typedef detail::SequenceReader<policy_qualifier, ::TC_X509_policy_qualifiers_init,
                               ::TC_X509_policy_qualifier_next>
    PolicyQualifierReader;
#endif

#if TC_X509_EXT_SELECTED(POLICIES)
typedef ::TC_X509_policy policy;
/** The reader retains and updates one caller-owned OID slot per policy. */
class PolicyReader {
  detail::Cursor<::TC_X509_policy_reader> cursor_;

public:
  PolicyReader() noexcept = default;
  PolicyReader(const PolicyReader&) = delete;
  PolicyReader& operator=(const PolicyReader&) = delete;
  /** Start a bounded reader. Keep the input encoding alive until the last returned view is no
   * longer needed. */
  TC_CPP_NODISCARD result init(bytes value, const limits& bounds, bytes* seen,
                               size_t capacity) noexcept
  {
    return cursor_.init(::TC_X509_policies_init, value, bounds, seen, capacity);
  }
  /** Advance to the next item. Check the result for end of input before reading the borrowed
   * fields. */
  TC_CPP_NODISCARD result next(policy& item) noexcept
  {
    return cursor_.next(::TC_X509_policy_next, item);
  }
  /** Start a bounded reader. Keep the input encoding alive until the last returned view is no
   * longer needed. */
  template <size_t N>
  TC_CPP_NODISCARD result init(bytes value, const limits& bounds, bytes (&seen)[N]) noexcept
  {
    return init(value, bounds, seen, N);
  }
};
#endif

/* Each value is the contents of extnValue (RFC 5280 section 4.2).
 * Returned spans borrow the original DER, including unknown purpose OIDs. */
#if TC_X509_EXT_SELECTED(AUTHORITY_KEY_ID)
typedef ::TC_X509_authority_key_identifier authority_key_identifier;
/** AuthorityKeyIdentifier (RFC 5280 section 4.2.1.1) and SubjectKeyIdentifier (section
 * 4.2.1.2). Identifiers have no assumed hash or fixed length. */
TC_CPP_NODISCARD inline result read_authority_key_identifier(bytes value, const limits& bounds,
                                                             authority_key_identifier& out) noexcept
{
  return ::TC_X509_authority_key_identifier_read(value, &bounds, &out);
}
#endif
#if TC_X509_EXT_SELECTED(SUBJECT_KEY_ID)
/** Decode the SubjectKeyIdentifier extension value. The identifier refers to the supplied DER
 * storage. */
TC_CPP_NODISCARD inline result read_subject_key_identifier(bytes value, const limits& bounds,
                                                           bytes& out) noexcept
{
  return ::TC_X509_subject_key_identifier_read(value, &bounds, &out);
}
#endif
#if TC_X509_EXT_SELECTED(BASIC_CONSTRAINTS)
typedef ::TC_X509_basic_constraints basic_constraints;
/** BasicConstraints (RFC 5280 section 4.2.1.9). An explicit cA must be TRUE because DER omits
 * the DEFAULT, and pathLenConstraint requires cA, otherwise the result is INVALID. */
TC_CPP_NODISCARD inline result read_basic_constraints(bytes value, const limits& bounds,
                                                      basic_constraints& out) noexcept
{
  return ::TC_X509_basic_constraints_read(value, &bounds, &out);
}
#endif
#if TC_X509_EXT_SELECTED(NAME_CONSTRAINTS)
typedef ::TC_X509_name_constraints name_constraints;
/** NameConstraints (RFC 5280 section 4.2.1.10): the two optional, nonempty subtree lists, at
 * least one present. Spans contain the IMPLICIT sequence contents, without a SEQUENCE
 * wrapper. */
TC_CPP_NODISCARD inline result read_name_constraints(bytes value, const limits& bounds,
                                                     name_constraints& out) noexcept
{
  return ::TC_X509_name_constraints_read(value, &bounds, &out);
}
#endif
#if TC_X509_EXT_SELECTED(POLICY_CONSTRAINTS)
typedef ::TC_X509_policy_constraints policy_constraints;
/** PolicyConstraints (RFC 5280 section 4.2.1.11). At least one field must be present,
 * otherwise the result is INVALID. */
TC_CPP_NODISCARD inline result read_policy_constraints(bytes value, const limits& bounds,
                                                       policy_constraints& out) noexcept
{
  return ::TC_X509_policy_constraints_read(value, &bounds, &out);
}
#endif
#if TC_X509_EXT_SELECTED(KEY_USAGE)
/** KeyUsage (RFC 5280 section 4.2.1.3) as a combination of the key usage masks. At least one bit
 * must be set, and the DER named-bit rules apply: no trailing zero bits and at most nine
 * bits. */
TC_CPP_NODISCARD inline result read_key_usage(bytes value, const limits& bounds,
                                              uint16_t& usage) noexcept
{
  return ::TC_X509_key_usage_read(value, &bounds, &usage);
}
#endif
#if TC_X509_EXT_SELECTED(EXTENDED_KEY_USAGE)
/** Decode the nonempty sequence of key-purpose OIDs inside an EKU extension (RFC 5280 section
 * 4.2.1.12). oids receives each OID's contents, and capacity counts span slots. */
TC_CPP_NODISCARD inline result read_extended_key_usage(bytes value, const limits& bounds,
                                                       bytes* oids, size_t capacity,
                                                       size_t& count) noexcept
{
  return ::TC_X509_extended_key_usage_read(value, &bounds, oids, capacity, &count);
}
/** Decode the permitted key purposes. Keep the extension bytes alive while iterating them. */
template <size_t N>
TC_CPP_NODISCARD inline result read_extended_key_usage(bytes value, const limits& bounds,
                                                       bytes (&oids)[N], size_t& count) noexcept
{
  return read_extended_key_usage(value, bounds, oids, N, count);
}
#endif

} // namespace x509
} // namespace tiny_crypto
#endif
