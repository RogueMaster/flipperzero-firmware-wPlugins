/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* PBKDF2 with HMAC-SHA, RFC 8018 section 5.2 and SP 800-132 section 5.3.
 * Configuration: TC_ENABLE_PBKDF2, TC_ENABLE_HMAC and the enabled SHA families.
 * Contracts: docs/api.md. */
#ifndef TINY_CRYPTO_PBKDF2_H_
#define TINY_CRYPTO_PBKDF2_H_

#include <tiny_crypto/common.h>

#if TC_ENABLE_PBKDF2
#ifdef __cplusplus
extern "C" {
#endif

/* Derive exactly output.capacity bytes, from 1 through UINT32_MAX digest
 * blocks. Password and salt are borrowed binary strings. Each may have NULL
 * data only when empty. They may overlap each other. Output must be disjoint
 * from both. All intermediate key material is wiped before return.
 *
 * Each block, including a partial block, costs iterations HMAC calls.
 * Return TC_RESULT_LIMIT before writing output if the total exceeds
 * max_hmac_calls. Zero permits no work. Bound password and salt lengths
 * separately. The application selects storage policy (SP 800-132 section 5).
 *
 * Return TC_OK on success or TC_ERROR for other failures. Invalid spans, overlap,
 * zero iterations and invalid output lengths leave output unchanged. A hash
 * failure during processing wipes the entire output. */
#define TC_PBKDF2_DECLARE(N)                                                                       \
  TC_status TC_PBKDF2_HMAC_SHA##N##_derive_bounded(TC_bytes password, TC_bytes salt,               \
                                                   uint32_t iterations, uint32_t max_hmac_calls,   \
                                                   TC_buffer output)

#if TC_ENABLE_SHA1
/** Derive output.capacity bytes using PBKDF2 with HMAC-SHA1. Each digest block costs
 * iterations calls. TC_RESULT_LIMIT leaves output unchanged when max_hmac_calls is
 * insufficient. */
TC_PBKDF2_DECLARE(1);
#endif
#if TC_ENABLE_SHA224
/** Derive output.capacity bytes using PBKDF2 with HMAC-SHA224. Each digest block costs
 * iterations calls. TC_RESULT_LIMIT leaves output unchanged when max_hmac_calls is
 * insufficient. */
TC_PBKDF2_DECLARE(224);
#endif
#if TC_ENABLE_SHA256
/** Derive output.capacity bytes using PBKDF2 with HMAC-SHA256. Each digest block costs
 * iterations calls. TC_RESULT_LIMIT leaves output unchanged when max_hmac_calls is
 * insufficient. */
TC_PBKDF2_DECLARE(256);
#endif
#if TC_ENABLE_SHA384
/** Derive output.capacity bytes using PBKDF2 with HMAC-SHA384. Each digest block costs
 * iterations calls. TC_RESULT_LIMIT leaves output unchanged when max_hmac_calls is
 * insufficient. */
TC_PBKDF2_DECLARE(384);
#endif
#if TC_ENABLE_SHA512
/** Derive output.capacity bytes using PBKDF2 with HMAC-SHA512. Each digest block costs
 * iterations calls. TC_RESULT_LIMIT leaves output unchanged when max_hmac_calls is
 * insufficient. */
TC_PBKDF2_DECLARE(512);
#endif

#undef TC_PBKDF2_DECLARE
#ifdef __cplusplus
}
#endif
#endif /* TC_ENABLE_PBKDF2 */
#endif /* TINY_CRYPTO_PBKDF2_H_ */
