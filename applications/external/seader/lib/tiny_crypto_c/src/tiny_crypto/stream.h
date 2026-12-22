/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* In-place ChaCha20 and Salsa20/20 stream ciphers.
 * Standards: RFC 8439 sections 2.3 and 2.4, Salsa20 specification sections 8-10.
 * Configuration: TC_ENABLE_CHACHA20, TC_ENABLE_SALSA20.
 * Limitations: confidentiality only. Authenticate data separately. Never
 * reuse a nonce under the same key or copy a live stream.
 * Work: no work budget. Each block supplies 64 bytes.
 * Contracts: docs/api.md. */
#ifndef TINY_CRYPTO_STREAM_H_
#define TINY_CRYPTO_STREAM_H_

#include <tiny_crypto/common.h>

#if TC_ENABLE_CHACHA20 || TC_ENABLE_SALSA20
/* Caller-owned storage. Fields are private to the implementation. */
/** Tracks the counter and unused keystream bytes across fragments. */
struct TC_stream_state {
  uint32_t input[16];
  uint32_t block[16];
  uint8_t position;
  uint8_t active;
};

#ifdef __cplusplus
extern "C" {
#endif

/* init starts a stream with a 32-byte key, the specified nonce and the
 * first block counter. Both inputs are borrowed for the call. Input overlap
 * with ctx returns TC_ERROR and preserves ctx. Other failed initializations
 * wipe any previous stream. Clear the context after use.
 *
 * xor encrypts or decrypts data.capacity bytes in place and retains unused
 * keystream across calls. Empty data may be NULL. Data must be disjoint from
 * ctx. A request beyond the final counter returns TC_RESULT_LIMIT. Invalid
 * arguments or inactive contexts return TC_ERROR. Rejected xor calls leave
 * both data and context unchanged. Success returns TC_OK.
 *
 * ctx_clear wipes the key and cached keystream and accepts NULL. */
#if TC_ENABLE_CHACHA20
/** Stream position and remaining keystream for a single ChaCha20 key and nonce. */
struct TC_ChaCha20_ctx {
  struct TC_stream_state state;
};
/** RFC 8439 ChaCha20 uses a 12-byte nonce and counters through UINT32_MAX. */
TC_status TC_ChaCha20_init(struct TC_ChaCha20_ctx* ctx, TC_bytes key, TC_bytes nonce,
                           uint32_t counter);
/** XOR the next portion of the keystream with data in place. Continue with the same context
 * only for fragments of this message. */
TC_status TC_ChaCha20_xor(struct TC_ChaCha20_ctx* ctx, TC_buffer data);
/** Wipe the ChaCha20 state before releasing or reusing its storage. */
void TC_ChaCha20_ctx_clear(struct TC_ChaCha20_ctx* ctx);
#endif

#if TC_ENABLE_SALSA20
/** Counter and keystream position for a single Salsa20 key and nonce. */
struct TC_Salsa20_ctx {
  struct TC_stream_state state;
};
/** Salsa20/20 uses an 8-byte nonce and counters through UINT64_MAX. */
TC_status TC_Salsa20_init(struct TC_Salsa20_ctx* ctx, TC_bytes key, TC_bytes nonce,
                          uint64_t counter);
/** XOR the next portion of the keystream with data in place. Continue with the same context
 * only for fragments of this message. */
TC_status TC_Salsa20_xor(struct TC_Salsa20_ctx* ctx, TC_buffer data);
/** Wipe the Salsa20 state before releasing or reusing its storage. */
void TC_Salsa20_ctx_clear(struct TC_Salsa20_ctx* ctx);
#endif

#ifdef __cplusplus
}
#endif
#endif
#endif
