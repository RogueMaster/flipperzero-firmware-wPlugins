/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * RFC 6960 OCSP response verification and request encoding. */
#include <tiny_crypto/common.h>
#if TC_X509_NEEDS_OCSP_VERIFY || TC_X509_NEEDS_OCSP_REQUEST_ENCODE || TC_ENABLE_X509_OCSP_REQUEST
#include <tiny_crypto/x509_ocsp.h>
#include "hash_info_internal.h"
#include "internal.h"
#include "tlv_internal.h"
#include <string.h>

static const uint8_t nonce_oid[] = {0x2b, 6, 1, 5, 5, 7, 0x30, 1, 2};

/* CertID hashes in RFC 6960 and the RFC 5019 profile. */
static int cert_id_hash_supported(TC_hash_algorithm hash)
{
  return hash == TC_HASH_SHA1 || hash == TC_HASH_SHA256;
}

#if TC_X509_NEEDS_OCSP_VERIFY || TC_X509_NEEDS_OCSP_REQUEST_ENCODE
#include "pki_hash_parts_internal.h"
#include "pki_names_internal.h"
#include "pki_storage_internal.h"

/* Hash one borrowed span under the parsing limits, charging work as every
 * PKI digest does. Callers pass SHA-1 or SHA-256, so out holds 32 bytes. */
static TC_TLV_result digest(TC_hash_algorithm algorithm, TC_bytes bytes,
                            const TC_TLV_limits* limits, uint8_t out[32], size_t* work)
{
  TC_hash_context context;
  const tc_pki_tree_workspace tree = {NULL, 0, work};
  return tc_pki_hash_parts(&bytes, 1, algorithm, limits, &tree, &context, out);
}

static int trust_anchor_present(const TC_X509_trust_anchor* issuer)
{
  return issuer && issuer->name.data && issuer->public_key.key.data;
}

#endif

#if TC_X509_NEEDS_OCSP_REQUEST_ENCODE || TC_ENABLE_X509_OCSP_REQUEST
/* Size of one element with a one-byte tag. */
static size_t der_size(size_t content)
{
  return tc_tlv_header_size(1, content) + content;
}

static uint8_t* der_header(uint8_t* out, uint8_t tag, size_t content)
{
  return tc_tlv_header_write(out, &tag, 1, content);
}

static uint8_t* der_bytes(uint8_t* out, uint8_t tag, TC_bytes bytes)
{
  out = der_header(out, tag, bytes.length);
  memcpy(out, bytes.data, bytes.length);
  return out + bytes.length;
}

/* Content and total sizes of one OCSPRequest (RFC 6960 4.1.1) with a single
 * Request and an optional RFC 9654 nonce requestExtension. */
typedef struct {
  size_t algorithm_content, cert_id_content, cert_id, request, extension_content, extension,
      extensions, tbs_content, tbs, total;
} request_layout;

static request_layout request_sizes(const tc_hash_info* info, size_t serial_length,
                                    size_t nonce_length)
{
  request_layout layout = {0};
  /* The hashes, nonce, and enclosing headers use fewer than 512 bytes. */
  if (serial_length > SIZE_MAX - 512 || !tc_tlv_header_size(1, serial_length))
    return layout;
  /* AlgorithmIdentifier { OID, NULL }. */
  layout.algorithm_content = der_size(info->oid.length) + 2;
  layout.cert_id_content = der_size(layout.algorithm_content) + 2 * der_size(info->digest_length) +
                           der_size(serial_length);
  layout.cert_id = der_size(layout.cert_id_content);
  layout.request = der_size(layout.cert_id);
  size_t extensions_wrapper = 0;
  if (nonce_length) {
    layout.extension_content = der_size(sizeof nonce_oid) + der_size(der_size(nonce_length));
    layout.extension = der_size(layout.extension_content);
    layout.extensions = der_size(layout.extension);
    extensions_wrapper = der_size(layout.extensions);
  }
  layout.tbs_content = der_size(layout.request) + extensions_wrapper;
  layout.tbs = der_size(layout.tbs_content);
  if (tc_tlv_header_size(1, layout.tbs))
    layout.total = der_size(layout.tbs);
  return layout;
}

static void write_request(uint8_t* encoded, const request_layout* layout, TC_bytes oid,
                          TC_bytes name_hash, TC_bytes key_hash, TC_bytes serial, TC_bytes nonce)
{
  uint8_t* cursor = der_header(encoded, TC_ASN1_SEQUENCE, layout->tbs);
  cursor = der_header(cursor, TC_ASN1_SEQUENCE, layout->tbs_content);
  cursor = der_header(cursor, TC_ASN1_SEQUENCE, layout->request);
  cursor = der_header(cursor, TC_ASN1_SEQUENCE, layout->cert_id);
  cursor = der_header(cursor, TC_ASN1_SEQUENCE, layout->cert_id_content);
  cursor = der_header(cursor, TC_ASN1_SEQUENCE, layout->algorithm_content);
  cursor = der_bytes(cursor, 6, oid);
  *cursor++ = 5;
  *cursor++ = 0;
  cursor = der_bytes(cursor, 4, name_hash);
  cursor = der_bytes(cursor, 4, key_hash);
  cursor = der_bytes(cursor, 2, serial);
  if (nonce.length) {
    cursor = der_header(cursor, 0xa2, layout->extensions);
    cursor = der_header(cursor, TC_ASN1_SEQUENCE, layout->extension);
    cursor = der_header(cursor, TC_ASN1_SEQUENCE, layout->extension_content);
    cursor = der_bytes(cursor, 6, (TC_bytes){nonce_oid, sizeof nonce_oid});
    cursor = der_header(cursor, 4, der_size(nonce.length));
    der_bytes(cursor, 4, nonce);
  }
}

#if TC_ENABLE_X509_OCSP_REQUEST
TC_TLV_result TC_X509_ocsp_request_write(const TC_X509_ocsp_cert_id* id, TC_bytes nonce,
                                         TC_buffer encoded, size_t* length)
{
  if (!id || !length || (nonce.length && (nonce.length < 32 || nonce.length > 128)))
    return TC_TLV_ARGUMENT;
  const TC_bytes writable[] = {{encoded.data, encoded.capacity},
                               {(const uint8_t*)length, sizeof *length}};
  const TC_bytes inputs[] = {{(const uint8_t*)id, sizeof *id},
                             id->issuer_name_hash,
                             id->issuer_key_hash,
                             id->serial,
                             nonce};
  if (!tc_internal_writes_disjoint(writable, 2, inputs, sizeof inputs / sizeof *inputs))
    return TC_TLV_ARGUMENT;
  tc_hash_info info;
  if (!cert_id_hash_supported(id->hash) || !tc_hash_info_get(id->hash, &info)) {
    *length = 0;
    return TC_TLV_UNSUPPORTED;
  }
  if (id->issuer_name_hash.length != info.digest_length ||
      id->issuer_key_hash.length != info.digest_length)
    return TC_TLV_ARGUMENT;
  *length = 0;
  const TC_bytes serial = id->serial;
  if (!serial.length || (serial.data[0] & 0x80) ||
      (serial.data[0] == 0 && (serial.length == 1 || !(serial.data[1] & 0x80))))
    return TC_TLV_INVALID;
  const request_layout layout = request_sizes(&info, serial.length, nonce.length);
  if (!layout.total)
    return TC_TLV_UNSUPPORTED;
  *length = layout.total;
  if (layout.total > encoded.capacity)
    return TC_TLV_LIMIT;
  write_request(encoded.data, &layout, info.oid, id->issuer_name_hash, id->issuer_key_hash, serial,
                nonce);
  return TC_TLV_OK;
}
#endif
#endif

#endif

#if TC_X509_NEEDS_OCSP_PARSE
#include "x509_signature_internal.h"
#include "der_internal.h"
#include <tiny_crypto/x509_ocsp.h>
#include "pki_internal.h"
#include "pki_hash_internal.h"
#include "pki_hash_parts_internal.h"
#include "pki_tree_internal.h"
#include "pki_source_internal.h"
#include "pki_extensions_internal.h"
#include "pki_reader_internal.h"
#include "pki_status_internal.h"
#include "pki_crl_reason_internal.h"
#include "hash_dispatch_internal.h"
#include "x509_ocsp_internal.h"
#include "x509_path_internal.h"
#include "x509_time_internal.h"
#include "tlv_internal.h"
#include "internal.h"
#include <string.h>

static const uint8_t basic_oid[] = {0x2b, 6, 1, 5, 5, 7, 0x30, 1, 1};

/* CertStatus choices in RFC 6960 section 4.2.1. */
typedef enum { OCSP_GOOD, OCSP_REVOKED, OCSP_UNKNOWN } ocsp_cert_status;

/* These readers apply parsing limits to one level. open_basic bounds the
 * whole BasicOCSPResponse tree first. */
static TC_TLV_result sequence(TC_bytes encoded, const TC_TLV_limits* limits, TC_TLV_reader* reader)
{
  TC_bytes contents;
  if (tc_der_sequence(encoded, &contents) != TC_TLV_OK)
    return TC_TLV_INVALID;
  return tc_tlv_reader_init(reader, contents, TC_TLV_DER, limits);
}

static TC_TLV_result time_value(const TC_TLV_element* element, TC_X509_time* out)
{
  return tc_tlv_tag_is(element, 0x18) ? tc_x509_time_value(element, out) : TC_TLV_INVALID;
}

typedef struct {
  TC_DER_algorithm algorithm;
  TC_bytes name_hash, key_hash, serial;
} ocsp_cert_id;

static TC_TLV_result read_cert_id(TC_bytes encoded, const TC_TLV_limits* limits, ocsp_cert_id* out)
{
  TC_TLV_reader reader;
  TC_TLV_element field;
  int negative;
  if (sequence(encoded, limits, &reader) != TC_TLV_OK ||
      tc_pki_field(&reader, TC_ASN1_SEQUENCE, &field) != TC_TLV_OK ||
      tc_der_algorithm_identifier(field.encoded, &out->algorithm) != TC_TLV_OK ||
      tc_pki_field(&reader, 4, &field) != TC_TLV_OK)
    return TC_TLV_INVALID;
  out->name_hash = field.value;
  if (tc_pki_field(&reader, 4, &field) != TC_TLV_OK)
    return TC_TLV_INVALID;
  out->key_hash = field.value;
  if (tc_pki_field(&reader, 2, &field) != TC_TLV_OK ||
      tc_der_integer(field.encoded, &out->serial, &negative) != TC_TLV_OK || negative ||
      !tc_pki_end(&reader))
    return TC_TLV_INVALID;
  return TC_TLV_OK;
}

/* Read the SEQUENCE inside an [1] EXPLICIT Extensions wrapper. */
static TC_TLV_result read_extensions(TC_bytes wrapper, const TC_TLV_limits* limits,
                                     TC_TLV_element* list)
{
  TC_TLV_reader outer;
  if (tc_pki_contents_reader(&outer, wrapper, limits) != TC_TLV_OK ||
      tc_pki_field(&outer, TC_ASN1_SEQUENCE, list) != TC_TLV_OK || !tc_pki_end(&outer))
    return TC_TLV_INVALID;
  return TC_TLV_OK;
}

typedef struct {
  TC_X509_time this_update, next_update, revocation_time;
  unsigned reason;
  int has_next_update, has_reason;
} ocsp_single_times;

/* revokedInfo: revocationTime GeneralizedTime, revocationReason [0] EXPLICIT
 * CRLReason OPTIONAL (RFC 6960 4.2.1). removeFromCRL appears only in delta
 * CRLs (RFC 5280 5.3.1), so a response that carries it is INVALID. */
static TC_TLV_result revoked_info(TC_bytes contents, const TC_TLV_limits* limits,
                                  ocsp_single_times* result)
{
  TC_TLV_reader revoked;
  TC_TLV_element field;
  if (tc_pki_contents_reader(&revoked, contents, limits) != TC_TLV_OK ||
      tc_pki_field(&revoked, 0x18, &field) != TC_TLV_OK ||
      time_value(&field, &result->revocation_time) != TC_TLV_OK)
    return TC_TLV_INVALID;
  if (!tc_pki_end(&revoked)) {
    if (tc_pki_field(&revoked, 0xa0, &field) != TC_TLV_OK ||
        tc_pki_crl_reason_read(field.value, &result->reason) != TC_TLV_OK ||
        result->reason == TC_PKI_CRL_REASON_REMOVE)
      return TC_TLV_INVALID;
    result->has_reason = 1;
  }
  return tc_pki_end(&revoked) ? TC_TLV_OK : TC_TLV_INVALID;
}

static TC_TLV_result read_single_status(TC_TLV_reader* reader, const TC_TLV_limits* limits,
                                        ocsp_single_times* result, ocsp_cert_status* cert_status)
{
  TC_TLV_element field;
  if (tc_tlv_next(reader, &field) != TC_TLV_OK || field.header.tag_length != 1)
    return TC_TLV_INVALID;
  switch (field.header.tag[0]) {
  case 0x80:
    if (field.value.length)
      return TC_TLV_INVALID;
    *cert_status = OCSP_GOOD;
    break;
  case 0x82:
    if (field.value.length)
      return TC_TLV_INVALID;
    *cert_status = OCSP_UNKNOWN;
    break;
  case 0xa1: {
    TC_TLV_result status = revoked_info(field.value, limits, result);
    if (status != TC_TLV_OK)
      return status;
    *cert_status = OCSP_REVOKED;
    break;
  }
  default:
    return TC_TLV_UNSUPPORTED;
  }
  if (tc_pki_field(reader, 0x18, &field) != TC_TLV_OK ||
      time_value(&field, &result->this_update) != TC_TLV_OK)
    return TC_TLV_INVALID;
  if (!tc_pki_end(reader)) {
    TC_TLV_reader date;
    TC_TLV_reader probe = *reader;
    if (tc_tlv_next(&probe, &field) != TC_TLV_OK)
      return TC_TLV_INVALID;
    if (tc_tlv_tag_is(&field, 0xa0)) {
      *reader = probe;
      if (tc_pki_contents_reader(&date, field.value, limits) != TC_TLV_OK ||
          tc_pki_field(&date, 0x18, &field) != TC_TLV_OK || !tc_pki_end(&date) ||
          time_value(&field, &result->next_update) != TC_TLV_OK)
        return TC_TLV_INVALID;
      result->has_next_update = 1;
    }
  }
  return TC_TLV_OK;
}

static TC_TLV_result read_response_data(TC_bytes encoded, const TC_TLV_limits* limits,
                                        TC_TLV_reader* tail, TC_TLV_element* responses,
                                        TC_X509_time* produced_at, TC_bytes* responder, int* by_key)
{
  TC_TLV_reader reader;
  TC_TLV_element field;
  TC_TLV_result status = sequence(encoded, limits, &reader);
  if (status != TC_TLV_OK)
    return status;
  TC_TLV_reader probe = reader;
  if (tc_tlv_next(&probe, &field) != TC_TLV_OK)
    return TC_TLV_INVALID;
  if (tc_tlv_tag_is(&field, 0xa0)) {
    TC_TLV_reader version;
    if (tc_pki_contents_reader(&version, field.value, limits) != TC_TLV_OK ||
        tc_pki_field(&version, 2, &field) != TC_TLV_OK || !tc_pki_end(&version) ||
        field.value.length != 1 || field.value.data[0] != 0)
      return TC_TLV_UNSUPPORTED;
    if (tc_tlv_next(&probe, &field) != TC_TLV_OK)
      return TC_TLV_INVALID;
  }
  reader = probe;
  if (field.header.tag_length != 1)
    return TC_TLV_INVALID;
  if (tc_tlv_tag_is(&field, 0xa1)) {
    TC_TLV_reader name;
    TC_TLV_element value;
    if (tc_pki_contents_reader(&name, field.value, limits) != TC_TLV_OK ||
        tc_pki_field(&name, TC_ASN1_SEQUENCE, &value) != TC_TLV_OK || !tc_pki_end(&name))
      return TC_TLV_INVALID;
    *responder = value.encoded;
    *by_key = 0;
  } else if (tc_tlv_tag_is(&field, 0xa2)) {
    TC_TLV_reader key;
    TC_TLV_element value;
    if (tc_pki_contents_reader(&key, field.value, limits) != TC_TLV_OK ||
        tc_pki_field(&key, 4, &value) != TC_TLV_OK || !tc_pki_end(&key) || value.value.length != 20)
      return TC_TLV_INVALID;
    *responder = value.value;
    *by_key = 1;
  } else
    return TC_TLV_INVALID;
  if (tc_pki_field(&reader, 0x18, &field) != TC_TLV_OK ||
      time_value(&field, produced_at) != TC_TLV_OK ||
      tc_pki_field(&reader, TC_ASN1_SEQUENCE, &field) != TC_TLV_OK)
    return TC_TLV_INVALID;
  *tail = reader;
  *responses = field;
  return TC_TLV_OK;
}

/* responseBytes is an OCTET STRING in the outer tree. Frame and charge the
 * encapsulated BasicOCSPResponse separately. */
static TC_TLV_result open_basic(TC_bytes encoded, const TC_TLV_limits* limits,
                                const tc_pki_tree_workspace* tree, TC_TLV_reader* reader,
                                TC_bytes* tbs)
{
  TC_TLV_element field;
  TC_TLV_result status =
      tc_pki_tree_open(encoded, TC_ASN1_SEQUENCE, TC_TLV_DER, limits, tree, reader);
  if (status != TC_TLV_OK)
    return status;
  if (tc_pki_field(reader, TC_ASN1_SEQUENCE, &field) != TC_TLV_OK)
    return TC_TLV_INVALID;
  *tbs = field.encoded;
  return TC_TLV_OK;
}

static TC_TLV_result read_basic_signature(TC_TLV_reader* reader, const TC_TLV_limits* limits,
                                          TC_DER_algorithm* algorithm, TC_bytes* signature,
                                          TC_TLV_element* certificates)
{
  TC_TLV_element field;
  unsigned unused;
  if (tc_pki_field(reader, TC_ASN1_SEQUENCE, &field) != TC_TLV_OK ||
      tc_der_algorithm_identifier(field.encoded, algorithm) != TC_TLV_OK ||
      tc_pki_field(reader, 3, &field) != TC_TLV_OK ||
      tc_der_bit_string(field.encoded, signature, &unused) != TC_TLV_OK || unused ||
      !signature->length)
    return TC_TLV_INVALID;
  if (!tc_pki_end(reader)) {
    TC_TLV_reader embedded;
    if (tc_pki_field(reader, 0xa0, &field) != TC_TLV_OK ||
        tc_pki_contents_reader(&embedded, field.value, limits) != TC_TLV_OK ||
        tc_pki_field(&embedded, TC_ASN1_SEQUENCE, &field) != TC_TLV_OK || !tc_pki_end(&embedded))
      return TC_TLV_INVALID;
    *certificates = field;
  }
  return tc_pki_end(reader) ? TC_TLV_OK : TC_TLV_INVALID;
}

static TC_TLV_result read_envelope(TC_bytes encoded, const TC_TLV_limits* limits,
                                   TC_X509_ocsp_response_code* code, TC_bytes* basic)
{
  TC_TLV_reader reader, bytes;
  TC_TLV_element field;
  TC_bytes oid;
  TC_TLV_result status = sequence(encoded, limits, &reader);
  if (status != TC_TLV_OK || tc_pki_field(&reader, 0x0a, &field) != TC_TLV_OK ||
      field.value.length != 1)
    return TC_TLV_INVALID;
  *code = (TC_X509_ocsp_response_code)field.value.data[0];
  if (*code != TC_X509_OCSP_SUCCESSFUL) {
    if (!tc_pki_end(&reader))
      return TC_TLV_INVALID;
    switch (*code) {
    case TC_X509_OCSP_MALFORMED_REQUEST:
    case TC_X509_OCSP_INTERNAL_ERROR:
    case TC_X509_OCSP_TRY_LATER:
    case TC_X509_OCSP_SIG_REQUIRED:
    case TC_X509_OCSP_UNAUTHORIZED:
      return TC_TLV_OK;
    default:
      return TC_TLV_INVALID;
    }
  }
  if (tc_pki_field(&reader, 0xa0, &field) != TC_TLV_OK || !tc_pki_end(&reader) ||
      tc_pki_contents_reader(&reader, field.value, limits) != TC_TLV_OK ||
      tc_pki_field(&reader, TC_ASN1_SEQUENCE, &field) != TC_TLV_OK || !tc_pki_end(&reader) ||
      tc_pki_contents_reader(&bytes, field.value, limits) != TC_TLV_OK ||
      tc_pki_field(&bytes, 6, &field) != TC_TLV_OK || tc_der_oid(field.encoded, &oid) != TC_TLV_OK)
    return TC_TLV_INVALID;
  if (!tc_pki_equal(oid, (TC_bytes){basic_oid, sizeof basic_oid}))
    return TC_TLV_UNSUPPORTED;
  if (tc_pki_field(&bytes, 4, &field) != TC_TLV_OK || !tc_pki_end(&bytes))
    return TC_TLV_INVALID;
  *basic = field.value;
  return TC_TLV_OK;
}

#if TC_ENABLE_X509_OCSP_READ
static TC_TLV_result read_single_syntax(TC_bytes encoded, const TC_TLV_limits* limits)
{
  TC_TLV_reader reader;
  TC_TLV_element field;
  ocsp_cert_id id;
  ocsp_cert_status cert_status;
  ocsp_single_times times;
  if (sequence(encoded, limits, &reader) != TC_TLV_OK ||
      tc_pki_field(&reader, TC_ASN1_SEQUENCE, &field) != TC_TLV_OK ||
      read_cert_id(field.encoded, limits, &id) != TC_TLV_OK)
    return TC_TLV_INVALID;
  TC_TLV_result status = read_single_status(&reader, limits, &times, &cert_status);
  if (status != TC_TLV_OK)
    return status;
  if (!tc_pki_end(&reader)) {
    TC_TLV_element extensions;
    if (tc_pki_field(&reader, 0xa1, &field) != TC_TLV_OK ||
        read_extensions(field.value, limits, &extensions) != TC_TLV_OK ||
        !extensions.value.length || !tc_pki_end(&reader))
      return TC_TLV_INVALID;
  }
  return TC_TLV_OK;
}

static TC_TLV_result read_basic_syntax(TC_bytes encoded, const TC_TLV_limits* limits,
                                       const tc_pki_tree_workspace* tree, size_t max_responses,
                                       TC_X509_ocsp_response* out)
{
  TC_TLV_reader basic, data, responses;
  TC_TLV_element field = {0}, certificates = {0};
  TC_TLV_result status = open_basic(encoded, limits, tree, &basic, &out->signed_bytes);
  if (status == TC_TLV_OK)
    status = read_response_data(out->signed_bytes, limits, &data, &field, &out->produced_at,
                                &out->responder, &out->responder_by_key);
  if (status != TC_TLV_OK)
    return status;
  out->responses = field.encoded;
  status = tc_pki_contents_reader(&responses, field.value, limits);
  if (status != TC_TLV_OK)
    return status;
  while ((status = tc_tlv_next(&responses, &field)) == TC_TLV_OK) {
    if (out->response_count == max_responses)
      return TC_TLV_LIMIT;
    status = read_single_syntax(field.encoded, limits);
    if (status != TC_TLV_OK)
      return status;
    ++out->response_count;
  }
  if (status != TC_TLV_END)
    return status;
  if (!out->response_count)
    return TC_TLV_INVALID;
  if (!tc_pki_end(&data)) {
    TC_TLV_element extensions;
    if (tc_pki_field(&data, 0xa1, &field) != TC_TLV_OK ||
        read_extensions(field.value, limits, &extensions) != TC_TLV_OK ||
        !extensions.value.length || !tc_pki_end(&data))
      return TC_TLV_INVALID;
    out->extensions = extensions.encoded;
  }
  status = read_basic_signature(&basic, limits, &out->signature_algorithm, &out->signature,
                                &certificates);
  if (status == TC_TLV_OK)
    out->certificates = certificates.encoded;
  return status;
}

TC_TLV_result TC_X509_ocsp_response_read(TC_bytes encoded, const TC_TLV_limits* limits,
                                         TC_TLV_frames frames, size_t max_responses, size_t* work,
                                         TC_X509_ocsp_response* out)
{
  if (!max_responses)
    return TC_TLV_ARGUMENT;
  TC_TLV_result status = tc_pki_reader_storage(encoded, limits, frames, work, out, sizeof *out);
  if (status != TC_TLV_OK)
    return status;
  const tc_pki_tree_workspace tree = {frames.data, frames.capacity, work};
  TC_TLV_element outer;
  status = tc_pki_tree_read(encoded, TC_TLV_DER, limits, &tree, &outer);
  if (status != TC_TLV_OK)
    return status;
  if (outer.encoded.length != encoded.length)
    return TC_TLV_INVALID;
  TC_X509_ocsp_response_code code;
  TC_bytes basic;
  status = read_envelope(encoded, limits, &code, &basic);
  if (status != TC_TLV_OK)
    return status;
  TC_X509_ocsp_response parsed = {0};
  parsed.code = code;
  if (code == TC_X509_OCSP_SUCCESSFUL)
    status = read_basic_syntax(basic, limits, &tree, max_responses, &parsed);
  if (status == TC_TLV_OK)
    *out = parsed;
  return status;
}
#endif

#if TC_X509_NEEDS_OCSP_VERIFY
static const uint8_t nocheck_oid[] = {0x2b, 6, 1, 5, 5, 7, 0x30, 1, 5};
static const uint8_t ocsp_signing_oid[] = {0x2b, 6, 1, 5, 5, 7, 3, 9};

typedef struct {
  TC_bytes tbs, signature, responder, embedded, nonce;
  TC_DER_algorithm algorithm;
  TC_X509_ocsp_report result;
  ocsp_cert_status status;
  int responder_by_key, matched, nonce_present;
} ocsp_response;

/* CertID needs only these spans of the target DER. The full certificate
 * view can leave scope before the BasicOCSPResponse is parsed. */
typedef struct {
  TC_bytes issuer, serial;
} ocsp_target;

static TC_TLV_result cert_id_matches(TC_bytes encoded, const ocsp_target* target,
                                     const TC_X509_ocsp_verify_request* request, size_t* work,
                                     int* matched)
{
  const TC_X509_trust_anchor* issuer = request->issuer;
  ocsp_cert_id id;
  TC_hash_algorithm hash;
  tc_hash_info info;
  uint8_t computed[32];
  TC_TLV_result status = read_cert_id(encoded, request->parsing, &id);
  if (status != TC_TLV_OK)
    return status;
  const TC_TLV_result hash_status = tc_pki_hash_algorithm(&id.algorithm, &hash);
  if (hash_status != TC_TLV_OK && hash_status != TC_TLV_UNSUPPORTED)
    return hash_status;
  *matched = 0;
  if (!tc_pki_equal(id.serial, target->serial))
    return TC_TLV_OK;
  if (hash_status != TC_TLV_OK)
    return hash_status;
  if (!cert_id_hash_supported(hash) || !tc_hash_available(hash))
    return TC_TLV_UNSUPPORTED;
  if (!tc_hash_info_get(hash, &info) || id.name_hash.length != info.digest_length ||
      id.key_hash.length != info.digest_length)
    return TC_TLV_INVALID;
  /* RFC 6960 section 4.1.1: issuerNameHash covers the DER of the issuer
   * field in the certificate being checked. */
  status = digest(hash, target->issuer, request->parsing, computed, work);
  if (status != TC_TLV_OK)
    return status;
  if (memcmp(id.name_hash.data, computed, info.digest_length))
    return TC_TLV_OK;
  status = digest(hash, issuer->public_key.key, request->parsing, computed, work);
  if (status == TC_TLV_OK)
    *matched = !memcmp(id.key_hash.data, computed, info.digest_length);
  return status;
}

/* Extension check state. Only responseExtensions may carry a nonce. */
typedef struct {
  const TC_TLV_limits* limits;
  int allow_nonce, nonce_present;
  TC_bytes nonce;
} ocsp_extensions;

/* RFC 9654 2.1: the nonce extnValue is an OCTET STRING of 1..128 octets and
 * the extension is non-critical. Unknown critical extensions are
 * unsupported (RFC 5280 4.2). tc_pki_extensions_visit rejects empty lists and
 * duplicate OIDs. */
static TC_TLV_result ocsp_extension(void* context, const TC_X509_extension* extension)
{
  ocsp_extensions* state = context;
  TC_TLV_element value;
  if (!tc_pki_equal(extension->oid, (TC_bytes){nonce_oid, sizeof nonce_oid}))
    return extension->critical ? TC_TLV_UNSUPPORTED : TC_TLV_OK;
  if (!state->allow_nonce || extension->critical ||
      tc_tlv_read_definite(extension->value, TC_TLV_DER, state->limits, &value) != TC_TLV_OK ||
      !tc_tlv_tag_is(&value, 4) || value.encoded.length != extension->value.length ||
      !value.value.length || value.value.length > 128)
    return TC_TLV_INVALID;
  state->nonce = value.value;
  state->nonce_present = 1;
  return TC_TLV_OK;
}

/* wrapper holds the contents of an [1] EXPLICIT Extensions field. */
static TC_TLV_result extensions(TC_bytes wrapper, const TC_X509_ocsp_verify_request* request,
                                const TC_X509_path_workspace* workspace, size_t* work,
                                ocsp_extensions* state)
{
  TC_TLV_element list;
  const tc_pki_tree_workspace tree = {workspace->frames.data, workspace->frames.capacity, work};
  TC_TLV_result status = read_extensions(wrapper, request->parsing, &list);
  if (status != TC_TLV_OK)
    return status;
  return tc_pki_extensions_visit(list.encoded, request->parsing, &tree, workspace->oids,
                                 workspace->oid_capacity, ocsp_extension, state);
}

static TC_TLV_result single_response(TC_bytes encoded, const ocsp_target* target,
                                     const TC_X509_ocsp_verify_request* request,
                                     const TC_X509_path_workspace* workspace, size_t* work,
                                     ocsp_response* parsed)
{
  TC_TLV_reader reader;
  TC_TLV_element field;
  ocsp_single_times result = {0};
  ocsp_cert_status cert_status;
  int matched;
  TC_TLV_result status = sequence(encoded, request->parsing, &reader);
  if (status != TC_TLV_OK || tc_pki_field(&reader, TC_ASN1_SEQUENCE, &field) != TC_TLV_OK)
    return TC_TLV_INVALID;
  status = cert_id_matches(field.encoded, target, request, work, &matched);
  if (status != TC_TLV_OK)
    return status;
  status = read_single_status(&reader, request->parsing, &result, &cert_status);
  if (status != TC_TLV_OK)
    return status;
  if (!tc_pki_end(&reader)) {
    if (tc_pki_field(&reader, 0xa1, &field) != TC_TLV_OK)
      return TC_TLV_INVALID;
    ocsp_extensions single = {request->parsing, 0, 0, {NULL, 0}};
    status = extensions(field.value, request, workspace, work, &single);
    if (status != TC_TLV_OK)
      return status;
  }
  if (!tc_pki_end(&reader))
    return TC_TLV_INVALID;
  if (matched) {
    if (parsed->matched)
      return TC_TLV_INVALID;
    parsed->matched = 1;
    parsed->status = cert_status;
    parsed->result.this_update = result.this_update;
    parsed->result.next_update = result.next_update;
    parsed->result.has_next_update = result.has_next_update;
    parsed->result.revocation_time = result.revocation_time;
    parsed->result.reason = result.reason;
    parsed->result.has_reason = result.has_reason;
  }
  return TC_TLV_OK;
}

static TC_TLV_result response_data(TC_bytes encoded, const ocsp_target* target,
                                   const TC_X509_ocsp_verify_request* request,
                                   const TC_X509_path_workspace* workspace, size_t* work,
                                   ocsp_response* parsed)
{
  TC_TLV_reader reader, responses;
  TC_TLV_element field;
  TC_TLV_result status =
      read_response_data(encoded, request->parsing, &reader, &field, &parsed->result.produced_at,
                         &parsed->responder, &parsed->responder_by_key);
  if (status != TC_TLV_OK)
    return status;
  status = tc_pki_contents_reader(&responses, field.value, request->parsing);
  if (status != TC_TLV_OK)
    return status;
  size_t count = 0;
  while ((status = tc_tlv_next(&responses, &field)) == TC_TLV_OK) {
    if (++count > request->max_responses)
      return TC_TLV_LIMIT;
    if (!tc_tlv_tag_is(&field, TC_ASN1_SEQUENCE))
      return TC_TLV_INVALID;
    status = single_response(field.encoded, target, request, workspace, work, parsed);
    if (status != TC_TLV_OK)
      return status;
  }
  if (status != TC_TLV_END || !count || !parsed->matched)
    return TC_TLV_INVALID;
  if (!tc_pki_end(&reader)) {
    if (tc_pki_field(&reader, 0xa1, &field) != TC_TLV_OK)
      return TC_TLV_INVALID;
    ocsp_extensions response = {request->parsing, 1, 0, {NULL, 0}};
    status = extensions(field.value, request, workspace, work, &response);
    if (status != TC_TLV_OK)
      return status;
    parsed->nonce = response.nonce;
    parsed->nonce_present = response.nonce_present;
  }
  return tc_pki_end(&reader) ? TC_TLV_OK : TC_TLV_INVALID;
}

static TC_TLV_result basic_response(TC_bytes encoded, const ocsp_target* target,
                                    const TC_X509_ocsp_verify_request* request,
                                    const TC_X509_path_workspace* workspace, size_t* work,
                                    ocsp_response* parsed)
{
  TC_TLV_reader reader;
  TC_TLV_element certificates = {0};
  const tc_pki_tree_workspace tree = {workspace->frames.data, workspace->frames.capacity, work};
  TC_TLV_result status = open_basic(encoded, request->parsing, &tree, &reader, &parsed->tbs);
  if (status == TC_TLV_OK)
    status = response_data(parsed->tbs, target, request, workspace, work, parsed);
  if (status == TC_TLV_OK)
    status = read_basic_signature(&reader, request->parsing, &parsed->algorithm, &parsed->signature,
                                  &certificates);
  if (status == TC_TLV_OK)
    parsed->embedded = certificates.value;
  return status;
}

static TC_TLV_result parse_response(const TC_X509_ocsp_verify_request* request,
                                    const ocsp_target* target,
                                    const TC_X509_path_workspace* workspace, size_t* work,
                                    ocsp_response* parsed)
{
  TC_X509_ocsp_response_code code;
  TC_bytes basic;
  TC_TLV_result status = read_envelope(request->response, request->parsing, &code, &basic);
  if (status != TC_TLV_OK)
    return status;
  if (code == TC_X509_OCSP_MALFORMED_REQUEST)
    return TC_TLV_INVALID;
  if (code != TC_X509_OCSP_SUCCESSFUL)
    return TC_TLV_UNSUPPORTED;
  return basic_response(basic, target, request, workspace, work, parsed);
}

/* Freshness of a parsed response (RFC 6960 3.2 items 5 and 6, 4.2.2.1) under
 * the shared revocation time rule. producedAt may be at most skew ahead of
 * at. A response without nextUpdate is fresh only under a nonzero
 * max_age_seconds. Response times that cannot be converted are INVALID. */
static TC_TLV_result time_check(const TC_X509_ocsp_verify_request* request,
                                const TC_X509_ocsp_report* result)
{
  int64_t now, produced;
  tc_x509_freshness freshness;
  if (tc_x509_time_to_unix(&request->time.at, &now) != TC_TLV_OK ||
      tc_x509_time_to_unix(&result->produced_at, &produced) != TC_TLV_OK ||
      produced > now + (int64_t)request->time.clock_skew_seconds)
    return TC_TLV_INVALID;
  if (tc_x509_freshness_at(&request->time, &result->this_update,
                           result->has_next_update ? &result->next_update : NULL,
                           &freshness) != TC_TLV_OK)
    return TC_TLV_INVALID;
  if (freshness == TC_X509_FRESH_CURRENT ||
      (freshness == TC_X509_FRESH_NO_NEXT_UPDATE && request->time.max_age_seconds))
    return TC_TLV_OK;
  return TC_TLV_INVALID;
}

static TC_TLV_result name_matches(TC_bytes left, TC_bytes right,
                                  const TC_X509_ocsp_verify_request* request,
                                  const TC_X509_path_workspace* workspace, size_t* work,
                                  int* matched)
{
  return tc_x509_name_equal(left, right, request->parsing, &workspace->names, work, matched);
}

/* A byKey ResponderID is the SHA-1 hash of the responder's subjectPublicKey
 * BIT STRING value (RFC 6960 4.2.1). The build requires SHA-1 for OCSP. */
static TC_TLV_result responder_matches(const ocsp_response* response, TC_bytes name, TC_bytes key,
                                       const TC_X509_ocsp_verify_request* request,
                                       const TC_X509_path_workspace* workspace, size_t* work,
                                       int* matched)
{
  if (!response->responder_by_key)
    return name_matches(response->responder, name, request, workspace, work, matched);
  uint8_t computed[32];
  TC_TLV_result status = digest(TC_HASH_SHA1, key, request->parsing, computed, work);
  if (status == TC_TLV_OK)
    *matched = !memcmp(response->responder.data, computed, 20);
  return status;
}

/* INVALID when the signature does not verify under key. */
static TC_TLV_result verify_signature(const ocsp_response* response, const TC_X509_public_key* key,
                                      const TC_X509_ocsp_verify_request* request, size_t* work)
{
  const TC_bytes message = response->tbs;
  return tc_pki_signature_status(tc_x509_signature_verify_message(
      &message, 1, &response->algorithm, response->signature, key, request->signatures, work));
}

/* RFC 6960 4.2.2.2: the delegate is issued directly by the CA that issued
 * the certificate and carries id-kp-OCSPSigning. Validate it with that
 * purpose as the last certificate of the path above its issuer, under the
 * anchor's path controls (RFC 5937 section 3.1). That also checks its
 * signature, validity with skew, digitalSignature in a present key usage,
 * critical extensions and the constraints of the anchor and every issuer.
 * anyExtendedKeyUsage does not authorize it. */
static TC_TLV_result delegate_path(TC_bytes encoded, const TC_X509_ocsp_verify_request* request,
                                   const tc_x509_ocsp_issuer_path* above,
                                   const TC_X509_path_workspace* workspace, size_t* work,
                                   TC_X509_public_key* key)
{
  const size_t count = above->count + 1;
  const TC_bytes* chain = &encoded;
  if (above->count) {
    if (above->path_capacity < count)
      return TC_TLV_LIMIT;
    memcpy(above->path, above->issuers, above->count * sizeof *above->issuers);
    above->path[above->count] = encoded;
    chain = above->path;
  }
  TC_X509_path_options options;
  TC_X509_path_report validated;
  memset(&options, 0, sizeof options);
  options.at = request->time.at;
  options.clock_skew_seconds = request->time.clock_skew_seconds;
  options.parsing = *request->parsing;
  options.max_certificates = count;
  /* Each certificate is bounded by parsing->max_input. */
  options.max_input = request->parsing->max_input > SIZE_MAX / count
                          ? SIZE_MAX
                          : request->parsing->max_input * count;
  options.signatures = *request->signatures;
  options.purpose = (TC_bytes){ocsp_signing_oid, sizeof ocsp_signing_oid};
  options.key_usage = TC_KEY_USAGE_DIGITAL_SIGNATURE;
  options.flags = TC_X509_PATH_REQUIRE_EXTENDED_KEY_USAGE | TC_X509_PATH_INHIBIT_ANY_PURPOSE |
                  TC_X509_PATH_PURPOSE_TARGET_ONLY;
  TC_X509_path_status status = tc_x509_path_validate_anchor(chain, count, above->anchor, &options,
                                                            workspace, work, &validated);
  if (status == TC_X509_PATH_VALID)
    *key = validated.public_key;
  return tc_x509_path_result_status(status);
}

/* id-pkix-ocsp-nocheck has a NULL value (RFC 6960 4.2.2.2.1). */
static TC_TLV_result delegate_nocheck(const TC_X509_certificate* signer,
                                      const TC_TLV_limits* limits, size_t* work, int* nocheck)
{
  TC_bytes value;
  const TC_TLV_result status = tc_pki_extension_find(
      signer, (TC_bytes){nocheck_oid, sizeof nocheck_oid}, limits, work, &value);
  if (status != TC_TLV_OK)
    return status;
  if (value.data && tc_der_null(value) != TC_TLV_OK)
    return TC_TLV_INVALID;
  *nocheck = value.data != NULL;
  return TC_TLV_OK;
}

/* Delegate candidates come from the response certs field, then the store.
 * max_certificates bounds the candidates examined across both sources. */
typedef struct {
  size_t examined;
  int nocheck;
  TC_bytes certificate;
} delegate_search;

/* Try one candidate as a delegated responder. OK with search->certificate
 * set means the candidate is authorized and signed the response. A candidate
 * that is malformed, unauthorized or unsupported leaves the search running.
 * LIMIT and ARGUMENT stop it. */
static TC_TLV_result try_candidate(TC_bytes encoded, const ocsp_response* response,
                                   const TC_X509_ocsp_verify_request* request,
                                   const tc_x509_ocsp_issuer_path* above,
                                   const TC_X509_path_workspace* workspace, size_t* work,
                                   delegate_search* search)
{
  if (search->examined++ >= request->max_certificates)
    return TC_TLV_LIMIT;
  TC_X509_workspace parser = {workspace->frames, workspace->oids, workspace->oid_capacity};
  TC_X509_certificate signer;
  TC_X509_public_key key;
  int matches = 0, nocheck = 0;
  TC_TLV_result status = tc_x509_read(encoded, request->parsing, &parser, &signer);
  if (status == TC_TLV_OK)
    status = responder_matches(response, signer.subject, signer.public_key.key, request, workspace,
                               work, &matches);
  if (status == TC_TLV_OK && !matches)
    return TC_TLV_OK;
  if (status == TC_TLV_OK)
    status = delegate_path(encoded, request, above, workspace, work, &key);
  if (status == TC_TLV_OK)
    status = delegate_nocheck(&signer, request->parsing, work, &nocheck);
  if (status == TC_TLV_OK)
    status = verify_signature(response, &key, request, work);
  if (status == TC_TLV_OK) {
    search->certificate = encoded;
    search->nocheck = nocheck;
  }
  return status == TC_TLV_LIMIT || status == TC_TLV_ARGUMENT ? status : TC_TLV_OK;
}

static TC_TLV_result authorize_response(ocsp_response* response,
                                        const TC_X509_ocsp_verify_request* request,
                                        const tc_x509_ocsp_issuer_path* above,
                                        const TC_X509_store_source* delegates,
                                        const TC_X509_path_workspace* workspace, size_t* work)
{
  int matches;
  TC_TLV_result status =
      responder_matches(response, request->issuer->name, request->issuer->public_key.key, request,
                        workspace, work, &matches);
  if (status != TC_TLV_OK)
    return status;
  if (matches) {
    /* A signature that does not verify under the issuer key may still come
     * from a delegate with the same ResponderID. */
    status = verify_signature(response, &request->issuer->public_key, request, work);
    if (status != TC_TLV_INVALID)
      return status;
  }
  delegate_search search = {0, 0, {NULL, 0}};
  if (response->embedded.data) {
    TC_TLV_reader embedded;
    TC_TLV_element element;
    status = tc_pki_contents_reader(&embedded, response->embedded, request->parsing);
    if (status != TC_TLV_OK)
      return status;
    while (!search.certificate.data && (status = tc_tlv_next(&embedded, &element)) == TC_TLV_OK) {
      if (!tc_tlv_tag_is(&element, TC_ASN1_SEQUENCE))
        return TC_TLV_INVALID;
      status = try_candidate(element.encoded, response, request, above, workspace, work, &search);
      if (status != TC_TLV_OK)
        return status;
    }
    if (!search.certificate.data && status != TC_TLV_END)
      return status;
  }
  for (size_t i = 0; delegates && !search.certificate.data && i < delegates->candidate_count; ++i) {
    TC_bytes candidate;
    status = tc_pki_source_candidate(delegates, i, work, &candidate);
    if (status != TC_TLV_OK)
      return status;
    status = try_candidate(candidate, response, request, above, workspace, work, &search);
    if (status != TC_TLV_OK)
      return status;
  }
  if (!search.certificate.data)
    return TC_TLV_INVALID;
  response->result.responder_certificate = search.certificate;
  response->result.responder_nocheck = search.nocheck;
  return TC_TLV_OK;
}

/* Verify after the entry checks. out is written only on OK. */
static TC_TLV_result verify_response(const TC_X509_ocsp_verify_request* request,
                                     const tc_x509_ocsp_issuer_path* above,
                                     const TC_X509_store_source* delegates,
                                     const TC_X509_path_workspace* workspace, size_t* work,
                                     TC_X509_ocsp_report* out)
{
  if (request->response.length > *work)
    return TC_TLV_LIMIT;
  *work -= request->response.length;
  TC_TLV_result status =
      tc_tlv_walk(request->response, TC_TLV_DER, request->parsing, workspace->frames, NULL, NULL);
  if (status != TC_TLV_OK)
    return status;
  ocsp_target target;
  {
    TC_X509_workspace parser = {workspace->frames, workspace->oids, workspace->oid_capacity};
    TC_X509_certificate certificate;
    status = tc_x509_read(request->certificate, request->parsing, &parser, &certificate);
    if (status != TC_TLV_OK)
      return status;
    int matches;
    status =
        name_matches(certificate.issuer, request->issuer->name, request, workspace, work, &matches);
    if (status != TC_TLV_OK || !matches)
      return status == TC_TLV_OK ? TC_TLV_INVALID : status;
    target.issuer = certificate.issuer;
    target.serial = certificate.serial;
  }
  ocsp_response parsed;
  memset(&parsed, 0, sizeof parsed);
  status = parse_response(request, &target, workspace, work, &parsed);
  if (status != TC_TLV_OK)
    return status;
  if (request->expected_nonce.length &&
      (!parsed.nonce_present || !tc_pki_equal(request->expected_nonce, parsed.nonce)))
    return TC_TLV_INVALID;
  status = time_check(request, &parsed.result);
  if (status == TC_TLV_OK)
    status = authorize_response(&parsed, request, above, delegates, workspace, work);
  if (status != TC_TLV_OK)
    return status;
  /* An authenticated unknown status gives no revocation decision. */
  if (parsed.status == OCSP_UNKNOWN)
    return TC_TLV_UNSUPPORTED;
  parsed.result.status =
      parsed.status == OCSP_REVOKED ? TC_X509_REVOCATION_REVOKED : TC_X509_REVOCATION_GOOD;
  *out = parsed.result;
  return TC_TLV_OK;
}

TC_TLV_result tc_x509_ocsp_response_verify_path(const TC_X509_ocsp_verify_request* request,
                                                const tc_x509_ocsp_issuer_path* above,
                                                const TC_X509_path_workspace* workspace,
                                                size_t* work, TC_X509_ocsp_report* out)
{
  if (!request || !above || !above->anchor || (above->count && !above->issuers) ||
      (above->path_capacity && !above->path) || !workspace || !work || !out ||
      !request->response.data || !request->certificate.data ||
      !trust_anchor_present(request->issuer) || !request->parsing || !request->signatures ||
      !workspace->frames.data || !workspace->oids || !request->max_responses ||
      (request->certificates && request->certificates->candidate_count &&
       !request->certificates->candidate) ||
      (request->expected_nonce.length &&
       (!request->expected_nonce.data || request->expected_nonce.length < 32 ||
        request->expected_nonce.length > 128)) ||
      tc_x509_time_check(&request->time.at) != TC_TLV_OK)
    return TC_TLV_ARGUMENT;
  /* Every scratch array the delegate path may use is a write, so no input can
   * alias it. Store candidates arrive later and are checked as they are read. */
  enum {
    OCSP_WRITE_WORK = TC_X509_PATH_STORAGE_COUNT,
    OCSP_WRITE_REPORT,
    OCSP_WRITE_DELEGATE_PATH,
    OCSP_WRITE_COUNT
  };
  TC_bytes writes[OCSP_WRITE_COUNT];
  {
    tc_pki_storage_plan plan;
    tc_pki_storage_plan_begin(&plan, writes, OCSP_WRITE_COUNT, SIZE_MAX);
    tc_x509_path_storage_plan(&plan, workspace);
    TC_PKI_PLAN_WRITE(&plan, work, 1);
    TC_PKI_PLAN_WRITE(&plan, out, 1);
    TC_PKI_PLAN_WRITE(&plan, above->path, above->path_capacity);
    tc_pki_storage_plan_seal(&plan);
    TC_PKI_PLAN_INPUT(&plan, request, 1);
    TC_PKI_PLAN_INPUT(&plan, request->issuer, 1);
    TC_PKI_PLAN_INPUT(&plan, request->parsing, 1);
    TC_PKI_PLAN_INPUT(&plan, request->signatures, 1);
    if (request->certificates)
      TC_PKI_PLAN_INPUT(&plan, request->certificates, 1);
    TC_PKI_PLAN_INPUT(&plan, workspace, 1);
    TC_PKI_PLAN_INPUT(&plan, above, 1);
    TC_PKI_PLAN_INPUT(&plan, above->anchor, 1);
    TC_PKI_PLAN_INPUT(&plan, above->issuers, above->count);
    const TC_bytes inputs[] = {request->response, request->certificate, request->expected_nonce};
    tc_pki_storage_plan_input_spans(&plan, inputs, sizeof inputs / sizeof *inputs);
    tc_x509_trust_anchor_plan_inputs(&plan, request->issuer);
    tc_x509_store_anchor_plan_inputs(&plan, above->anchor);
    tc_pki_storage_plan_input_spans(&plan, above->issuers, above->count);
    if (tc_pki_storage_plan_finish(&plan, NULL) != TC_TLV_OK)
      return TC_TLV_ARGUMENT;
  }

  /* Only the delegate search reads the store. Its guard borrows writes
   * through the last candidate read. */
  tc_pki_source_guard guard = {request->certificates, writes, OCSP_WRITE_COUNT};
  TC_X509_store_source store;
  const TC_X509_store_source* delegates = NULL;
  if (request->certificates) {
    store = tc_pki_source_guard_bind(&guard);
    delegates = &store;
  }
  TC_TLV_result status = verify_response(request, above, delegates, workspace, work, out);
  if (status != TC_TLV_OK)
    memset(out, 0, sizeof *out);
  return status;
}

TC_TLV_result TC_X509_ocsp_response_verify(const TC_X509_ocsp_verify_request* request,
                                           const TC_X509_path_workspace* workspace, size_t* work,
                                           TC_X509_ocsp_report* out)
{
  /* The bare issuer is the anchor of a one-certificate delegate path. */
  TC_X509_store_anchor issuer;
  memset(&issuer, 0, sizeof issuer);
  if (request && request->issuer)
    issuer.trust = *request->issuer;
  const tc_x509_ocsp_issuer_path above = {&issuer, NULL, 0, NULL, 0};
  return tc_x509_ocsp_response_verify_path(request, &above, workspace, work, out);
}

#endif
#endif

#if TC_X509_NEEDS_OCSP_REQUEST_ENCODE
TC_TLV_result TC_X509_ocsp_request_encode(const TC_X509_ocsp_encode_request* request,
                                          const TC_X509_path_workspace* workspace, size_t* work,
                                          TC_buffer encoded, size_t* length)
{
  if (!request)
    return TC_TLV_ARGUMENT;
  const TC_bytes certificate = request->certificate;
  const TC_X509_trust_anchor* issuer = request->issuer;
  const TC_hash_algorithm hash = request->hash;
  const TC_bytes nonce = request->nonce;
  const TC_TLV_limits* parsing = request->parsing;
  tc_hash_info info;
  if (!certificate.data || !trust_anchor_present(issuer) || !parsing || !workspace ||
      !workspace->frames.data || !workspace->oids || !work || !length ||
      (nonce.length && (!nonce.data || nonce.length < 32 || nonce.length > 128)))
    return TC_TLV_ARGUMENT;
  /* encoded, length and work are written. Every borrowed input stays clear
   * of them. */
  TC_bytes writes[3];
  tc_pki_storage_plan plan;
  tc_pki_storage_plan_begin(&plan, writes, 3, SIZE_MAX);
  tc_pki_storage_plan_write_span(&plan, (TC_bytes){encoded.data, encoded.capacity});
  TC_PKI_PLAN_WRITE(&plan, length, 1);
  TC_PKI_PLAN_WRITE(&plan, work, 1);
  tc_pki_storage_plan_seal(&plan);
  TC_PKI_PLAN_INPUT(&plan, request, 1);
  TC_PKI_PLAN_INPUT(&plan, issuer, 1);
  const TC_bytes inputs[] = {certificate, issuer->name, issuer->public_key.key, nonce};
  tc_pki_storage_plan_input_spans(&plan, inputs, sizeof inputs / sizeof *inputs);
  if (tc_pki_storage_plan_finish(&plan, NULL) != TC_TLV_OK)
    return TC_TLV_ARGUMENT;
  /* Every later failure reports no encoding, except a short buffer. */
  *length = 0;
#if TC_X509_OCSP_REQUEST_HASH_ALGORITHMS != TC_OCSP_REQUEST_HASH_ALL_ENABLED
  const unsigned hash_bit =
      hash == TC_HASH_SHA1 ? TC_OCSP_REQUEST_HASH_SHA1 : TC_OCSP_REQUEST_HASH_SHA256;
  if (!(TC_X509_OCSP_REQUEST_HASH_ALGORITHMS & hash_bit))
    return TC_TLV_UNSUPPORTED;
#endif
  if (!cert_id_hash_supported(hash) || !tc_hash_available(hash) || !tc_hash_info_get(hash, &info))
    return TC_TLV_UNSUPPORTED;
  TC_X509_workspace parser = {workspace->frames, workspace->oids, workspace->oid_capacity};
  TC_X509_certificate target;
  TC_TLV_result status = tc_x509_read(certificate, parsing, &parser, &target);
  if (status != TC_TLV_OK)
    return status;
  int matched;
  status =
      tc_x509_name_equal(target.issuer, issuer->name, parsing, &workspace->names, work, &matched);
  if (status != TC_TLV_OK || !matched)
    return status == TC_TLV_OK ? TC_TLV_INVALID : status;
  const request_layout layout = request_sizes(&info, target.serial.length, nonce.length);
  if (!layout.total)
    return TC_TLV_UNSUPPORTED;
  if (layout.total > encoded.capacity) {
    *length = layout.total;
    return TC_TLV_LIMIT;
  }

  uint8_t name_hash[64], key_hash[64];
  if (info.digest_length > sizeof name_hash)
    return TC_TLV_UNSUPPORTED;
  /* RFC 6960 section 4.1.1: hash the certificate's issuer encoding. The
   * DN check above only ties that issuer to the anchor. */
  status = digest(hash, target.issuer, parsing, name_hash, work);
  if (status == TC_TLV_OK)
    status = digest(hash, issuer->public_key.key, parsing, key_hash, work);
  if (status != TC_TLV_OK)
    return status;
  write_request(encoded.data, &layout, info.oid, (TC_bytes){name_hash, info.digest_length},
                (TC_bytes){key_hash, info.digest_length}, target.serial, nonce);
  *length = layout.total;
  return TC_TLV_OK;
}

#endif
