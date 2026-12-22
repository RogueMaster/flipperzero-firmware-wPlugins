/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* Sequential BLAKE2b and BLAKE2s, with an optional key (RFC 7693).
 * Configuration: TC_ENABLE_BLAKE2. Contracts: docs/api.md. */
#ifndef TINY_CRYPTO_BLAKE2_H_
#define TINY_CRYPTO_BLAKE2_H_

#include <tiny_crypto/common.h>

#if TC_ENABLE_BLAKE2
#define TC_BLAKE2B_MAX_DIGESTLEN 64u
#define TC_BLAKE2B_MAX_KEYLEN 64u
#define TC_BLAKE2B_BLOCKLEN 128u
#define TC_BLAKE2S_MAX_DIGESTLEN 32u
#define TC_BLAKE2S_MAX_KEYLEN 32u
#define TC_BLAKE2S_BLOCKLEN 64u

/* Caller-owned state. Treat members as private. The byte counter includes
 * the buffered final block and, in keyed mode, one padded key block. */
/** Running BLAKE2b state including the selected digest length. */
struct TC_BLAKE2B_ctx {
  uint64_t state[8], count, count_high;
  uint8_t buf[TC_BLAKE2B_BLOCKLEN], buf_len, digest_length;
};

/** Running BLAKE2s state including the selected digest length. */
struct TC_BLAKE2S_ctx {
  uint32_t state[8];
  uint64_t count;
  uint8_t buf[TC_BLAKE2S_BLOCKLEN], buf_len, digest_length;
};

#ifdef __cplusplus
extern "C" {
#endif

/** Initialize or restart a stream. The digest length is part of the hash
 * parameters. BLAKE2b accepts 1..64 digest bytes and 0..64 key bytes.
 * BLAKE2s accepts 1..32 digest bytes and 0..32 key bytes. An empty key
 * selects unkeyed hashing. Choose a digest length appropriate for the
 * protocol's security requirements.
 *
 * All spans are borrowed for the call and must be disjoint from ctx. Empty
 * spans may have NULL data. Return TC_OK on success or TC_ERROR on invalid
 * arguments. Init preserves ctx on key overlap and wipes it on other errors. */
TC_status TC_BLAKE2B_init(struct TC_BLAKE2B_ctx* ctx, size_t digest_length, TC_bytes key);
/** Set the digest length to 1 through 32 bytes and supply up to 32 key bytes. Pass an empty
 * key for unkeyed hashing. */
TC_status TC_BLAKE2S_init(struct TC_BLAKE2S_ctx* ctx, size_t digest_length, TC_bytes key);

/** Append data. The total byte count must stay below 2^128 for BLAKE2b and
 * 2^64 for BLAKE2s. Inactive contexts and overflows return TC_ERROR.
 * Rejected update and final calls leave the context and output unchanged. */
TC_status TC_BLAKE2B_update(struct TC_BLAKE2B_ctx* ctx, TC_bytes data);
/** Append bytes to an active BLAKE2s stream. The total byte count must stay below 2^64. */
TC_status TC_BLAKE2S_update(struct TC_BLAKE2S_ctx* ctx, TC_bytes data);

/** Finish an active stream and wipe ctx. out.capacity must exactly match the
 * digest length passed to init. A failed final can be retried. */
TC_status TC_BLAKE2B_final(struct TC_BLAKE2B_ctx* ctx, TC_buffer out);
/** Write the digest of the length selected during initialization. Keep the output separate
 * from the context. */
TC_status TC_BLAKE2S_final(struct TC_BLAKE2S_ctx* ctx, TC_buffer out);

/** Wipe an unfinished stream, including any buffered key. NULL is accepted. */
void TC_BLAKE2B_ctx_clear(struct TC_BLAKE2B_ctx* ctx);
/** Wipe the BLAKE2S state before releasing or reusing its storage. */
void TC_BLAKE2S_ctx_clear(struct TC_BLAKE2S_ctx* ctx);

#ifdef __cplusplus
}
#endif
#endif
#endif
