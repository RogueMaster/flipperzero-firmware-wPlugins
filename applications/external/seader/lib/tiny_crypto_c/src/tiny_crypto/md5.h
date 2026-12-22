/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* MD5 checksums for downloads that publish them.
 * Standards: RFC 1321.
 * Configuration: TC_ENABLE_MD5.
 * Limitations: MD5 has broken collision resistance. Establish authenticity
 * through trusted transport or provisioning.
 * Work: every function charges no work budget.
 * Contracts: docs/api.md. Guide: docs/md5.md. */
#ifndef TINY_CRYPTO_MD5_H_
#define TINY_CRYPTO_MD5_H_
#include <tiny_crypto/common.h>

#if TC_ENABLE_MD5
#ifdef __cplusplus
extern "C" {
#endif

#define TC_MD5_DIGESTLEN 16
#define TC_MD5_BLOCKLEN 64

/* MD5 context. count is the number of bytes absorbed, buf holds the
 * partial block and buf_len is its fill level. Fields are private. */
/** Running checksum for legacy MD5 formats. */
struct TC_MD5_ctx {
  uint64_t count;
  uint32_t state[4];
  uint8_t buf_len;
  uint8_t active;
  uint8_t buf[TC_MD5_BLOCKLEN];
};

#if TC_MD5_PUBLIC_STREAM
/** MD5 (RFC 1321 section 3) follows the init, update, final, digest and
 * clear status contract in hash.h. Initialize before use and before reusing
 * a finalized context. update takes a span whose data may be NULL only when
 * it is empty, and the total message is limited to 2^64 - 1 bytes. Context
 * storage must be disjoint from input and digest buffers. One-shot input and
 * digest may overlap. Failed argument checks preserve context and output.
 * final and ctx_clear wipe the context. */
TC_status TC_MD5_init(struct TC_MD5_ctx* ctx);
/** Append the next fragment to a legacy MD5 checksum. Use SHA-256 or stronger for new
 * designs. */
TC_status TC_MD5_update(struct TC_MD5_ctx* ctx, TC_bytes data);
/** Finish a legacy MD5 checksum and write the 16-byte digest. */
TC_status TC_MD5_final(struct TC_MD5_ctx* ctx, uint8_t digest[TC_MD5_DIGESTLEN]);
/** Wipe the MD5 state before releasing or reusing its storage. */
void TC_MD5_ctx_clear(struct TC_MD5_ctx* ctx);
#endif
#if TC_MD5_PUBLIC_ONESHOT
/** Compute a 16-byte MD5 checksum for legacy formats. MD5 does not provide collision
 * resistance. */
TC_status TC_MD5_digest(TC_bytes data, uint8_t digest[TC_MD5_DIGESTLEN]);
#endif

#ifdef __cplusplus
}
#endif
#endif /* TC_ENABLE_MD5 */
#endif
