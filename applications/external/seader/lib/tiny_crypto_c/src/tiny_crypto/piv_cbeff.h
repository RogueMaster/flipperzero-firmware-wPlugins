/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* CBEFF framing and metadata for PIV biometric object records.
 * Standards: SP 800-76-2 section 9.2 and Tables 14 and 15.
 * Configuration: TC_PIV_ENABLE_CBEFF_READ, TC_PIV_ENABLE_CBEFF_METADATA,
 * and TC_PIV_ENABLE_CBEFF_FORMAT.
 * Contracts: docs/api.md. Guide: docs/piv-card.md. */
#ifndef TINY_CRYPTO_PIV_CBEFF_H_
#define TINY_CRYPTO_PIV_CBEFF_H_
#include <tiny_crypto/x509.h>
#ifdef __cplusplus
extern "C" {
#endif

/** Borrowed biometric record, signed content and signature from a PIV biometric container. */
typedef struct {
  TC_bytes signed_content, record, signature, fascn;
} TC_PIV_CBEFF;

#if TC_PIV_ENABLE_CBEFF_READ
/** Split the value of a PIV biometric object's BC field using the CBEFF
 * header of SP 800-76-2 section 9.2 and Table 14. The 88-byte header is part
 * of signed_content. Record and CMS signature blocks must be nonempty and
 * consume the complete input. Header version 3 is supported. Biometric
 * format, dates, quality and encryption metadata need
 * TC_PIV_CBEFF_metadata_read and application checks. All spans borrow
 * encoded. encoded and out must be disjoint. Charges no work.
 * Returns OK with out written. ARGUMENT for NULL out, NULL data with a
 * length, or overlap. UNSUPPORTED for another header version. INVALID for a
 * short header or block lengths that leave the input unfilled. out changes only
 * on OK. */
TC_TLV_result TC_PIV_CBEFF_read(TC_bytes encoded, TC_PIV_CBEFF* out);
#endif

/** Capture and format information decoded from the biometric header. */
typedef struct {
  TC_X509_time created, valid_from, valid_until;
  TC_bytes creator;
  uint16_t format_owner, format_type;
  uint32_t biometric_type;
  uint8_t data_type;
  int quality, encrypted;
} TC_PIV_CBEFF_metadata;

#if TC_PIV_ENABLE_CBEFF_METADATA
/** Read the SP 800-76-2 Table 14 metadata from a complete BC value. Checks the
 * framing of TC_PIV_CBEFF_read, the signed or signed-and-encrypted security
 * options, calendar values and the order creation <= validity start <=
 * validity end, the quality range -2..100, NUL-terminated printable creator
 * text and zero reserved bytes. The creator span borrows encoded. Format
 * identifiers are returned for application interpretation. valid_until is
 * biometric metadata. Credential expiration is an application decision.
 * encoded and out must be disjoint. Charges no work.
 * Returns OK with out written. ARGUMENT and UNSUPPORTED follow
 * TC_PIV_CBEFF_read. INVALID for framing or any metadata check. out changes
 * only on OK. */
TC_TLV_result TC_PIV_CBEFF_metadata_read(TC_bytes encoded, TC_PIV_CBEFF_metadata* out);
#endif

/** Identifies the record format used to interpret the biometric payload. */
typedef enum {
  TC_PIV_CBEFF_FORMAT_UNKNOWN,
  TC_PIV_CBEFF_FINGERPRINT_IMAGE,
  TC_PIV_CBEFF_FINGERPRINT_TEMPLATE,
  TC_PIV_CBEFF_IRIS_IMAGE,
  TC_PIV_CBEFF_FACE_IMAGE
} TC_PIV_CBEFF_format;

#if TC_PIV_ENABLE_CBEFF_FORMAT
/** Identify the SP 800-76-2 Table 15 header tuple of format owner, format
 * type, biometric type and processing level. NULL and unrecognized tuples
 * return UNKNOWN. Record contents, encryption and quality need separate
 * checks. Charges no work. */
TC_PIV_CBEFF_format TC_PIV_CBEFF_format_identify(const TC_PIV_CBEFF_metadata* metadata);
#endif

#ifdef __cplusplus
}
#endif
#endif
