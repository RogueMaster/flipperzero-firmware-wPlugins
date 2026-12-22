/*
 * SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
/* Shared types for every module: TC_bytes and TC_buffer spans, random
 * sources, TC_work_budget, the common result enums and constant-time helpers.
 * Configuration: includes config.h.
 * Work: the functions in this header charge no work budget.
 * Contracts: docs/api.md, including the result model and work-budget units. */
#ifndef TINY_CRYPTO_COMMON_H_
#define TINY_CRYPTO_COMMON_H_

#include <tiny_crypto/config.h>
#include <stddef.h>
#include <stdint.h>

/* Native header version. Feature selection and the host ABI are independent. */
#define TC_VERSION_MAJOR 3
#define TC_VERSION_MINOR 0
#define TC_VERSION_PATCH 0

#ifdef __cplusplus
extern "C" {
#endif

/** Modules share TC_result through names such as TC_RSA_INVALID and TC_TLV_MORE.
 * Keep card status words and revocation decisions separate from operation results. */
typedef enum {
  TC_RESULT_AUTH = -8,  /* Peer authentication failed and cleared the session. */
  TC_RESULT_STATE = -7, /* Operation requested in the wrong phase. */
  TC_RESULT_ERROR = -6,
  TC_RESULT_IO = -5,
  TC_RESULT_ARGUMENT = -4,
  TC_RESULT_UNSUPPORTED = -3,
  TC_RESULT_LIMIT = -2,
  TC_RESULT_INVALID = -1,
  TC_RESULT_OK = 0,
  TC_RESULT_END = 1,
  TC_RESULT_MORE = 2,
  TC_RESULT_IN_PROGRESS,
  TC_RESULT_CANCELLED,
  TC_RESULT_CARD_STATUS,
  TC_RESULT_REFUSED,
  TC_RESULT_ENTROPY,
  TC_RESULT_REVOKED,
  TC_RESULT_UNAVAILABLE,
  TC_RESULT_STALE,
  TC_RESULT_CHECKSUM_MISMATCH,
  TC_RESULT_SINK_ERROR,
  TC_RESULT_SOURCE_ERROR
} TC_result;

/* C99 and C++ clients must match the library's enum ABI. A direct-source
 * project can pin the target width in its shared TC_USER_CONFIG header. */
#ifdef TC_EXPECTED_RESULT_BYTES
typedef char tc_result_width_mismatch[(sizeof(TC_result) == TC_EXPECTED_RESULT_BYTES) ? 1 : -1];
#endif

/** Symmetric, hash, MAC and KDF APIs use the shared result type with compact
 * names. A failed authentication or comparison is INVALID. */
typedef TC_result TC_status;
#define TC_ERROR TC_RESULT_ERROR
#define TC_OK TC_RESULT_OK
#define TC_MISMATCH TC_RESULT_INVALID
/** Random-fill callback. user is the TC_random_source context. Fill all
 * length bytes of output from a cryptographically secure source and return
 * TC_OK, or return another status when the request cannot be filled in
 * full. Library operations treat any other status as a failed source and
 * discard output. */
typedef TC_status (*TC_random_fn)(void* user, uint8_t* output, size_t length);
/** Borrowed immutable bytes. Keep the backing storage alive and unchanged while
 * a reader or parsed view uses it. NULL data is valid only for an empty span. */
typedef struct {
  const uint8_t* data;
  size_t length;
} TC_bytes;

/** Caller-owned writable storage. capacity counts bytes. */
typedef struct {
  uint8_t* data;
  size_t capacity;
} TC_buffer;

/** A random callback and its context. The caller owns context and keeps it
 * alive while any operation holds the source. */
typedef struct {
  TC_random_fn fill;
  void* context;
} TC_random_source;

/** Remaining algorithm units for EC, RSA and key challenges. Each header gives
 * its unit and cost functions. Operations consume the budget on success and
 * on failure (docs/api.md, Work budgets). */
typedef struct {
  uint32_t remaining;
} TC_work_budget;

/** Shared execution resources for randomized public-key operations. */
typedef struct {
  TC_random_source random;
  size_t random_attempts;
  TC_work_budget work;
} TC_execution;

/** Credential validation combines signatures, trust policy and status evidence. */
typedef TC_result TC_credential_status;
#define TC_CREDENTIAL_VALID TC_RESULT_OK
#define TC_CREDENTIAL_INVALID TC_RESULT_INVALID
#define TC_CREDENTIAL_REVOKED TC_RESULT_REVOKED
#define TC_CREDENTIAL_UNSUPPORTED TC_RESULT_UNSUPPORTED
#define TC_CREDENTIAL_LIMIT TC_RESULT_LIMIT
#define TC_CREDENTIAL_ERROR TC_RESULT_ERROR
/* A required trust or evidence source is unavailable. */
#define TC_CREDENTIAL_UNAVAILABLE TC_RESULT_UNAVAILABLE

/** Each identifier exists whether or not its hash is enabled. */
typedef enum {
  TC_HASH_UNKNOWN,
  TC_HASH_SHA1,
  TC_HASH_SHA224,
  TC_HASH_SHA256,
  TC_HASH_SHA384,
  TC_HASH_SHA512
} TC_hash_algorithm;

/** Selects the curve and field width for point operations, signatures and key agreement. */
typedef enum {
  TC_EC_UNKNOWN,
  TC_EC_P256,
  TC_EC_P384,
  TC_EC_P521,
  TC_EC_P224,
  TC_EC_SECP256K1,
  TC_EC_BRAINPOOL_P256,
  TC_EC_BRAINPOOL_P384,
  TC_EC_BRAINPOOL_P512,
  TC_EC_P192
} TC_EC_curve;

/** Best-effort secret wipe: write zero to length bytes of memory through
 * volatile stores. GCC and Clang builds add a compiler memory barrier. This
 * defeats common dead-store removal. memory must be writable for length bytes.
 * NULL memory is a no-op for any length. Copies already held in CPU registers
 * or elsewhere remain. */
void TC_secure_zero(void* memory, size_t length);

/** Constant-time comparison of two spans. Lengths are public, and the scan
 * always covers every byte in the shorter span. a and b may overlap.
 * Returns TC_OK when the bytes are equal, TC_MISMATCH when any byte differs
 * or the lengths differ, and TC_ERROR for an invalid span. */
TC_status TC_ct_equal(TC_bytes a, TC_bytes b);

/* Shortest HMAC or KMAC tag in bytes. SP 800-107 Rev. 1 section 5.3.3 and
 * SP 800-185 section 8.4.2 forbid tags below 32 bits, so the _short_tag
 * entry points of both MACs start at this length. */
#define TC_HASH_MAC_MIN_TAG_LEN 4

#ifdef __cplusplus
}
#endif

#endif
