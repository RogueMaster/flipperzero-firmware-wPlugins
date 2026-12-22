/*
 * SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
/* AES block cipher and modes: CTR, CBC, ECB, OFB, GCM, CCM, EAX, EAX', SIV
 * and CMAC with a key size fixed by TC_AES_KEY_BITS.
 * Standards: FIPS 197, SP 800-38A (CTR, CBC, ECB, OFB), SP 800-38B (CMAC),
 * SP 800-38C (CCM), SP 800-38D (GCM), RFC 5297 (SIV), ANSI C12.22 (EAX').
 * Configuration: TC_ENABLE_AES, TC_AES_KEY_BITS, TC_AES_ENABLE_* per mode,
 * TC_AES_SBOX_MODE, TC_AES_GCM_GHASH_MODE, TC_AES_TINY and TC_MIN_TAG_LEN.
 * Limitations: GCM streams encryption only. The fast S-box and fast-table
 * GHASH have no cache-timing protection.
 * Work: every function charges no work budget. The functions return
 * TC_status (TC_OK, TC_MISMATCH or TC_ERROR).
 * Contracts: docs/api.md, including its AEAD, tag-length and block-mode rules. */
#ifndef TINY_CRYPTO_AES_H_
#define TINY_CRYPTO_AES_H_

#include <tiny_crypto/common.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Mode selection (define to 1/0 before including this header, or via -D).
 * Default build enables CTR only. CBC, ECB, OFB, CCM, EAX, EAX_PRIME, GCM,
 * SIV, and CMAC are opt-in so a build contains code and context fields only for
 * the modes it enables.
 */

#if TC_AES_GCM_GHASH_MODE == TC_AES_GCM_GHASH_MODE_HARDWARE
/* Platform hook required by the hardware GHASH profile. The application
 * defines it. It writes the GF(2^128) product left * right of
 * SP 800-38D section 6.3 to result, and it must succeed. The library passes
 * three distinct arrays. right is the hash subkey H. The hook must keep no
 * copy of its inputs after it returns. */
void TC_AES_GCM_hardware_multiply(uint8_t result[16], const uint8_t left[16],
                                  const uint8_t right[16]);
#endif

/* Modes that keep an IV in TC_AES_ctx. */
#define TC_AES_HAVE_IV (TC_AES_PUBLIC_CBC || TC_AES_ENABLE_CTR || TC_AES_ENABLE_OFB)

#define TC_AES_BLOCKLEN 16 /* AES block length in bytes (128-bit block only). */

#if TC_AES_KEY_BITS == 256
#define TC_AES_KEYLEN 32
#define TC_AES_KEY_EXP_SIZE 240
#elif TC_AES_KEY_BITS == 192
#define TC_AES_KEYLEN 24
#define TC_AES_KEY_EXP_SIZE 208
#else
#define TC_AES_KEYLEN 16
#define TC_AES_KEY_EXP_SIZE 176
#endif

/** Expanded AES key for single-block operations. */
struct TC_AES_key_ctx {
  uint8_t round_key[TC_AES_KEY_EXP_SIZE];
  uint8_t active;
};

/** Expanded AES key and mode-specific chaining state. Clear it when the key is retired. */
struct TC_AES_ctx {
  struct TC_AES_key_ctx key;
#if TC_AES_HAVE_IV
  uint8_t iv[TC_AES_BLOCKLEN];
  uint8_t iv_loaded; /* 1 once TC_AES_set_iv loaded an IV for this key. */
#if TC_AES_ENABLE_CTR
  uint8_t ctr_stream[TC_AES_BLOCKLEN];
  uint8_t ctr_pos;
  uint8_t ctr_exhausted; /* The counter wrapped. Set a new IV to continue. */
#endif
#if TC_AES_ENABLE_OFB
  uint8_t ofb_pos;
#endif
#endif
};

#if TC_ENABLE_AES
/** Expand a TC_AES_KEYLEN-byte key into the key schedule used by ECB
 * (FIPS 197 section 5.2). key must be disjoint from ctx.
 * Returns TC_OK, or TC_ERROR for a NULL argument, a key that overlaps ctx,
 * or, in the runtime S-box profile, a call before TC_AES_init_sbox. A NULL
 * ctx, or a key inside ctx, leaves ctx unchanged. Every other failure wipes
 * ctx, so a previous key is unusable after a failed re-init. */
TC_status TC_AES_key_init(struct TC_AES_key_ctx* ctx, TC_bytes key);
/** Wipe a key schedule. NULL is ignored. */
void TC_AES_key_ctx_clear(struct TC_AES_key_ctx* ctx);

/** Wipe an AES context, including the IV and streaming state. NULL is
 * ignored. */
void TC_AES_ctx_clear(struct TC_AES_ctx* ctx);

/** Key an AES context with TC_AES_KEYLEN bytes (FIPS 197 section 5.2). The
 * context holds no IV afterwards, so CBC, CTR and OFB return TC_ERROR until
 * TC_AES_set_iv loads one. key must be disjoint from ctx.
 * Returns TC_OK, or TC_ERROR under the TC_AES_key_init conditions. A NULL
 * ctx, or a key inside ctx, leaves ctx unchanged. Every other failure wipes
 * ctx. */
TC_status TC_AES_init(struct TC_AES_ctx* ctx, TC_bytes key);
#endif
#if TC_ENABLE_AES && TC_AES_SBOX_RUNTIME_TABLES
/** Build the S-boxes in RAM. Call it once before any key init. Until then,
 * every key init returns TC_ERROR. Each call rebuilds the tables with the
 * same values. A call writes the shared tables, so make it before sharing
 * AES across threads and never while another thread uses AES. */
void TC_AES_init_sbox(void);
#endif
#if TC_ENABLE_AES && TC_AES_HAVE_IV
/** Start a message: copy a 16-byte IV into ctx and reset the CTR and OFB
 * stream state. Call it after TC_AES_init and before each new message. Mode
 * calls after it continue that message: CBC chains from the last ciphertext
 * block, and CTR and OFB continue the keystream, so a message may span
 * several calls. The IV stays loaded until the next init or clear.
 * SP 800-38A Appendix C requires an unpredictable CBC IV and a unique OFB IV
 * per message, and Appendix B unique CTR counter blocks under one key.
 * Returns TC_OK, or TC_ERROR with ctx unchanged for a NULL argument, a
 * context without a key or an IV that overlaps ctx. */
TC_status TC_AES_set_iv(struct TC_AES_ctx* ctx, TC_bytes iv);
#endif

/*
 * The CBC, CTR, OFB and ECB functions below transform buf in place and share
 * one failure rule. They return TC_OK, or TC_ERROR with buf and ctx
 * unchanged for a NULL or unkeyed context, a context without an IV from
 * TC_AES_set_iv (CBC, CTR and OFB, even for an empty buf), a NULL buf with a
 * nonzero length, or a buf that overlaps ctx. CBC, CTR and OFB accept an
 * empty buffer. ECB requires exactly TC_AES_BLOCKLEN bytes. A block cipher
 * failure part way through wipes buf and clears ctx, so
 * neither partial output nor a broken chaining value survives. ECB takes a
 * const key schedule, so its failure wipes buf only.
 */

#if TC_ENABLE_AES && TC_AES_ENABLE_ECB_ENCRYPT
/** Encrypt or decrypt one TC_AES_BLOCKLEN-byte block in place (FIPS 197
 * sections 5.1 and 5.3, SP 800-38A section 6.1). ECB leaks equal blocks,
 * so use it only as a building block. */
TC_status TC_AES_ECB_encrypt(const struct TC_AES_key_ctx* ctx, TC_buffer buf);
#endif
#if TC_ENABLE_AES && TC_AES_ENABLE_ECB_DECRYPT
/** Decrypt exactly one 16-byte block in place with an initialized key schedule. Use a message
 * mode for longer inputs. */
TC_status TC_AES_ECB_decrypt(const struct TC_AES_key_ctx* ctx, TC_buffer buf);
#endif

#if TC_ENABLE_AES && TC_AES_ENABLE_CBC_ENCRYPT
/**
 * CBC (SP 800-38A section 6.2). length must be a multiple of
 * TC_AES_BLOCKLEN, and an unaligned length is an argument error. The caller
 * applies padding. The IV in ctx advances to the last ciphertext block, so
 * the next call continues the message.
 */
TC_status TC_AES_CBC_encrypt(struct TC_AES_ctx* ctx, TC_buffer buf);
#endif
#if TC_ENABLE_AES && TC_AES_ENABLE_CBC_DECRYPT
/** Decrypt whole 16-byte blocks in place and advance the IV to the last ciphertext block. The
 * caller removes padding. */
TC_status TC_AES_CBC_decrypt(struct TC_AES_ctx* ctx, TC_buffer buf);
#endif

#if TC_ENABLE_AES && TC_AES_ENABLE_CTR
/**
 * CTR (SP 800-38A section 6.5). Encrypt and decrypt are the same operation.
 * The IV is the big-endian counter block. It increments for every block, and
 * one IV covers at most 2^128 blocks across all calls. Returns TC_ERROR, with
 * buf and ctx unchanged, when the request would need a block beyond that
 * space. Once the counter wraps, further calls fail until TC_AES_set_iv
 * supplies a new IV. Unused keystream bytes serve the next call.
 */
TC_status TC_AES_CTR_crypt(struct TC_AES_ctx* ctx, TC_buffer buf);
#endif

#if TC_ENABLE_AES && TC_AES_ENABLE_OFB
/**
 * OFB (SP 800-38A section 6.4). Encrypt and decrypt are the same operation.
 * Unused output-block bytes serve the next call. OFB provides
 * confidentiality only. A context whose stream position is corrupted
 * returns TC_ERROR with buf unchanged.
 */
TC_status TC_AES_OFB_crypt(struct TC_AES_ctx* ctx, TC_buffer buf);
#endif

/*
 * One-shot AEAD contract (GCM, CCM, EAX, EAX', SIV). docs/api.md has the
 * full description.
 * - Encrypt writes plaintext.length bytes to ciphertext and tag.capacity tag
 *   bytes to tag. Decrypt writes ciphertext.length bytes to plaintext and
 *   checks tag.length tag bytes. The tag length is fixed for the key.
 *   EAX' and SIV take fixed-size tag arrays.
 * - CCM and EAX default entry points take tags of at least TC_MIN_TAG_LEN
 *   bytes (config.h, default 8). Their _short_tag forms take only the
 *   shorter lengths, for protocols that bound failed verifications
 *   (SP 800-38B Appendix A.2). GCM short tags follow SP 800-38D Appendix C.
 * - The text output capacity must be at least the text input length. For
 *   empty text, the output data pointer may be NULL regardless of capacity.
 * - Text input and output are exact aliases or fully disjoint. The tag is
 *   disjoint from the text output. SIV associated data and its descriptor
 *   array are disjoint from the text output. A violation returns TC_ERROR before a write.
 * - The key, and the nonce and AAD of GCM, CCM, EAX and EAX', may share
 *   storage with the text output. Each is read in full before the first
 *   output write.
 * - The caller keeps the key, nonce, AAD, text input and received tag stable
 *   for the duration of the call. GCM, CCM, EAX and EAX' decrypt read the
 *   ciphertext twice, once to authenticate it and once to decrypt it.
 * - TC_ERROR before any write: NULL key, NULL tag, NULL text or AAD with a
 *   nonzero length, short text output, a forbidden overlap, a nonce or tag
 *   length outside the mode's range, or a length above the mode's limit.
 * - GCM, CCM, EAX and EAX' decrypt authenticate before writing plaintext.
 *   SIV decrypt writes candidate plaintext and then recomputes the synthetic
 *   IV over the AD and that plaintext (RFC 5297 section 2.7).
 * - After the argument checks, every failure wipes input.length bytes of the
 *   text output: TC_MISMATCH for a tag that fails to verify and TC_ERROR for
 *   a cipher backend failure. In-place callers lose the input. The tag output
 *   is written only on success.
 */

#if TC_AES_ENABLE_GCM

/*
 * NIST SP 800-38D length limits (bit lengths converted to bytes):
 *   1 <= len(IV) <= 2^64-1 bits
 *   len(P) <= 2^39-256 bits  =>  TC_AES_GCM_MAX_PLAINTEXT_BYTES
 *   len(A) <= 2^64-1 bits
 * Tag length t (bits) is one of 128,120,112,104,96,64,32 and is fixed for the
 * key for the life of this context (passed at init).
 *
 * SP 800-38D Appendix C, last rows of Tables 1 and 2:
 *   t=32: |C|+|A| <= 2^10 bytes, at most 2^11 decryption calls per key.
 *   t=64: |C|+|A| <= 2^25 bytes, at most 2^17 decryption calls per key.
 * The library enforces packet sizes. The application counts all authenticated
 * decryption attempts across every instance using the key, including failures.
 */
#define TC_AES_GCM_MAX_PLAINTEXT_BYTES ((((uint64_t)1) << 36) - 32u)
#define TC_AES_GCM_MAX_AAD_BYTES (UINT64_MAX / 8u)
#define TC_AES_GCM_MAX_IV_BYTES (UINT64_MAX / 8u)
#define TC_AES_GCM_SHORT_TAG4_MAX_PACKET ((uint64_t)1 << 10) /* 1024 */
#define TC_AES_GCM_SHORT_TAG8_MAX_PACKET ((uint64_t)1 << 25) /* 33554432 */

/** State of a streaming GCM encryption. Finish to obtain the tag before releasing the
 * message. */
struct TC_AES_GCM_ctx {
  uint64_t aad_len;
  uint64_t text_len;
#if TC_AES_GCM_FIXED_KEY
  struct TC_AES_key_ctx key;
#else
  uint8_t round_key[TC_AES_MAX_SCHEDULE_BYTES(TC_AES_GCM_WIDTH_MASK)];
#if (TC_AES_GCM_WIDTH_MASK & (TC_AES_GCM_WIDTH_MASK - 1))
  uint8_t rounds;
#endif
#endif
  uint8_t h[TC_AES_BLOCKLEN];
  uint8_t j0[TC_AES_BLOCKLEN];
  uint8_t counter[TC_AES_BLOCKLEN];
  uint8_t stream[TC_AES_BLOCKLEN];
  uint8_t s[TC_AES_BLOCKLEN];
  uint8_t ghash[TC_AES_BLOCKLEN];
#if TC_AES_GCM_GHASH_MODE == TC_AES_GCM_GHASH_MODE_FAST_TABLE
  uint8_t ghash_table[16][TC_AES_BLOCKLEN];
#endif
  uint8_t stream_pos;
  uint8_t ghash_len;
  uint8_t tag_len; /* fixed for this key/context (SP 800-38D §5.2.1.2) */
  uint8_t phase;
};

#if TC_ENABLE_AES && TC_AES_GCM_SEAL_STREAM_MASK
/**
 * Streaming GCM encryption (SP 800-38D section 7.1). Decryption is one-shot
 * (TC_AES_GCM_decrypt), so the tag is verified before any plaintext is
 * released. The calls run init, aad_update, encrypt_update, then
 * encrypt_finish.
 *
 * init keys ctx and fixes tag_len for the message: 12..16 bytes, or 4 or 8
 * bytes through the short-tag initializer under the Appendix C packet
 * limits. iv.length is 1..TC_AES_GCM_MAX_IV_BYTES, and 12 bytes is the fast
 * path (section 7.1 step 2). key and iv must be disjoint from ctx and are
 * read only during init. Never reuse an IV with the same key (section 8).
 * Returns TC_OK, or TC_ERROR for a NULL argument, an empty or oversized IV,
 * a tag length outside the initializer's set, a key or IV that overlaps ctx,
 * or a key init failure. A NULL ctx, or a key or IV inside ctx, leaves ctx
 * unchanged. Every other failure wipes ctx.
 */
TC_status TC_AES_GCM_init(struct TC_AES_GCM_ctx* ctx, TC_bytes key, TC_bytes iv, size_t tag_len);
/** Begin GCM encryption under the short-tag policy. Use a fresh IV for every message under
 * the same key. */
TC_status TC_AES_GCM_init_short_tag(struct TC_AES_GCM_ctx* ctx, TC_bytes key, TC_bytes iv,
                                    size_t tag_len);

/** aad_update absorbs AAD, and encrypt_update encrypts buf in place and
 * absorbs the ciphertext. Supply all AAD first. An aad_update after the
 * first encrypt_update returns TC_ERROR. aad and buf must be disjoint from
 * ctx. A zero length accepts a NULL pointer.
 * Each returns TC_OK, or TC_ERROR with buf and ctx unchanged for a NULL,
 * uninitialized or finished context, a NULL pointer with a nonzero length,
 * an overlap, or a total above TC_AES_GCM_MAX_AAD_BYTES,
 * TC_AES_GCM_MAX_PLAINTEXT_BYTES or the short-tag packet limit. A cipher
 * backend failure wipes buf, clears ctx and returns TC_ERROR. */
TC_status TC_AES_GCM_aad_update(struct TC_AES_GCM_ctx* ctx, TC_bytes aad);
/** Encrypt the next plaintext fragment in place. Supply all associated data before the first
 * nonempty fragment. */
TC_status TC_AES_GCM_encrypt_update(struct TC_AES_GCM_ctx* ctx, TC_buffer buf);

/** Write the tag_len-byte tag chosen at init (section 7.1 steps 5 and 6).
 * Provide at least tag_len bytes of capacity and keep the written bytes
 * disjoint from ctx. Bytes beyond the tag stay unchanged. Returns TC_ERROR
 * with tag and ctx unchanged for a NULL argument, short capacity, overlap,
 * or an uninitialized or finished context. Otherwise finish consumes and
 * wipes ctx. A cipher backend failure returns TC_ERROR with tag unchanged. */
TC_status TC_AES_GCM_encrypt_finish(struct TC_AES_GCM_ctx* ctx, TC_buffer tag);

/** Wipe the key schedule, hash subkey and authentication state. NULL is
 * ignored. */
void TC_AES_GCM_ctx_clear(struct TC_AES_GCM_ctx* ctx);
#endif

#if TC_ENABLE_AES && TC_AES_GCM_SEAL_ONESHOT_MASK
/** One-shot GCM (SP 800-38D sections 7.1 and 7.2). Follows the one-shot
 * AEAD contract above. iv.length is 1..TC_AES_GCM_MAX_IV_BYTES. The default
 * forms take 12..16-byte tags and the _short_tag forms 4 or 8 bytes, under
 * the Appendix C packet limits. Text above TC_AES_GCM_MAX_PLAINTEXT_BYTES
 * returns TC_ERROR. */
TC_status TC_AES_GCM_encrypt(TC_bytes key, TC_bytes iv, TC_bytes aad, TC_bytes plaintext,
                             TC_buffer ciphertext, TC_buffer tag);
/** Encrypt and authenticate a message with AES-GCM under the explicit short-tag policy. Use a
 * fresh nonce for each message under the same key. */
TC_status TC_AES_GCM_encrypt_short_tag(TC_bytes key, TC_bytes iv, TC_bytes aad, TC_bytes plaintext,
                                       TC_buffer ciphertext, TC_buffer tag);

#endif

#if TC_ENABLE_AES && TC_AES_GCM_OPEN_MASK
/** Verify the tag before releasing plaintext. IV and tag lengths follow the
 * one-shot GCM contract above. */
TC_status TC_AES_GCM_decrypt(TC_bytes key, TC_bytes iv, TC_bytes aad, TC_bytes ciphertext,
                             TC_bytes tag, TC_buffer plaintext);
/** Authenticate and decrypt a message with AES-GCM under the explicit short-tag policy. Use
 * plaintext only on TC_OK. */
TC_status TC_AES_GCM_decrypt_short_tag(TC_bytes key, TC_bytes iv, TC_bytes aad, TC_bytes ciphertext,
                                       TC_bytes tag, TC_buffer plaintext);
#endif

#endif /* TC_AES_ENABLE_GCM */

#if TC_ENABLE_AES && TC_AES_ENABLE_CCM

#if TC_AES_CCM_SEAL_MASK
/** CCM (SP 800-38C sections 6.1 and 6.2) is a packet mode. Payload and AAD
 * lengths are known at entry. Follows the one-shot AEAD contract above. The
 * nonce is 7..13 bytes (Appendix A.1). CCM tags have an even length of
 * 4..16 bytes. The default entry points take those of at least
 * TC_MIN_TAG_LEN (8, 10, 12, 14 or 16 by default). The _short_tag forms take
 * those below it (4 or 6 by default). Any other tag length returns TC_ERROR.
 * Each direction accepts its configured key widths. The payload length must fit the 15 - nonce length byte length field. */
TC_status TC_AES_CCM_encrypt(TC_bytes key, TC_bytes nonce, TC_bytes aad, TC_bytes plaintext,
                             TC_buffer ciphertext, TC_buffer tag);
#endif
#if TC_AES_CCM_OPEN_MASK
/** Authenticate and decrypt a message with AES-CCM. Use plaintext only on TC_OK. */
TC_status TC_AES_CCM_decrypt(TC_bytes key, TC_bytes nonce, TC_bytes aad, TC_bytes ciphertext,
                             TC_bytes tag, TC_buffer plaintext);
#endif
#if TC_AES_CCM_SEAL_MASK
/** Encrypt and authenticate a message with AES-CCM under the explicit short-tag policy. Use a
 * fresh nonce for each message under the same key. */
TC_status TC_AES_CCM_encrypt_short_tag(TC_bytes key, TC_bytes nonce, TC_bytes aad,
                                       TC_bytes plaintext, TC_buffer ciphertext, TC_buffer tag);
#endif
#if TC_AES_CCM_OPEN_MASK
/** Authenticate and decrypt a message with AES-CCM under the explicit short-tag policy. Use
 * plaintext only on TC_OK. */
TC_status TC_AES_CCM_decrypt_short_tag(TC_bytes key, TC_bytes nonce, TC_bytes aad,
                                       TC_bytes ciphertext, TC_bytes tag, TC_buffer plaintext);
#endif

#endif

#if TC_ENABLE_AES && TC_AES_ENABLE_EAX

#if TC_AES_EAX_SEAL_MASK
/** EAX one-shot AEAD (Bellare, Rogaway and Wagner, "The EAX Mode of
 * Operation"). Follows the one-shot AEAD contract above. The tag is the
 * leading bytes of the 16-byte EAX tag. The default entry points take
 * TC_MIN_TAG_LEN..16 bytes. The _short_tag forms take 1..TC_MIN_TAG_LEN - 1
 * bytes. Other tag lengths, including 0, return TC_ERROR. The nonce may have
 * any length, including zero. Each direction accepts its configured key widths. */
TC_status TC_AES_EAX_encrypt(TC_bytes key, TC_bytes nonce, TC_bytes aad, TC_bytes plaintext,
                             TC_buffer ciphertext, TC_buffer tag);
#endif
#if TC_AES_EAX_OPEN_MASK
/** Authenticate and decrypt a message with AES-EAX. Use plaintext only on TC_OK. */
TC_status TC_AES_EAX_decrypt(TC_bytes key, TC_bytes nonce, TC_bytes aad, TC_bytes ciphertext,
                             TC_bytes tag, TC_buffer plaintext);
#endif
#if TC_AES_EAX_SEAL_MASK
/** Encrypt and authenticate a message with AES-EAX under the explicit short-tag policy. Use a
 * fresh nonce for each message under the same key. */
TC_status TC_AES_EAX_encrypt_short_tag(TC_bytes key, TC_bytes nonce, TC_bytes aad,
                                       TC_bytes plaintext, TC_buffer ciphertext, TC_buffer tag);
#endif
#if TC_AES_EAX_OPEN_MASK
/** Authenticate and decrypt a message with AES-EAX under the explicit short-tag policy. Use
 * plaintext only on TC_OK. */
TC_status TC_AES_EAX_decrypt_short_tag(TC_bytes key, TC_bytes nonce, TC_bytes aad,
                                       TC_bytes ciphertext, TC_bytes tag, TC_buffer plaintext);
#endif

#endif

#if TC_AES_ENABLE_EAX_PRIME

#define TC_AES_EAX_PRIME_TAG_LEN 4

#if TC_ENABLE_AES
#if TC_AES_EAX_PRIME_SEAL_MASK
/** ANSI C12.22 EAX'. Follows the one-shot AEAD contract above. The protocol
 * fixes the tag at four bytes, so EAX' is exempt from TC_MIN_TAG_LEN and has
 * no _short_tag form. The cleartext header is authenticated and serves as
 * the nonce. Each direction accepts its configured key widths. A NULL tag returns TC_ERROR. */
TC_status TC_AES_EAX_PRIME_encrypt(TC_bytes key, TC_bytes cleartext, TC_bytes plaintext,
                                   TC_buffer ciphertext, TC_buffer tag);
#endif
#if TC_AES_EAX_PRIME_OPEN_MASK
/** Verify the four-byte EAX prime tag with the original cleartext and ciphertext. Consume
 * plaintext only on TC_OK. */
TC_status TC_AES_EAX_PRIME_decrypt(TC_bytes key, TC_bytes cleartext, TC_bytes ciphertext,
                                   TC_bytes tag, TC_buffer plaintext);
#endif
#endif

#endif

#if TC_AES_ENABLE_CMAC

/* Full CMAC tag is one AES block. Shorter tags are the leading tag_len bytes. */
#define TC_AES_CMAC_TAG_MAX TC_AES_BLOCKLEN

#if TC_ENABLE_AES
#if TC_AES_CMAC_GENERATE_ONESHOT_MASK
/**
 * One-shot AES-CMAC (SP 800-38B section 6.2) over a key of a configured width.
 * tag_len must be in TC_MIN_TAG_LEN..TC_AES_CMAC_TAG_MAX. Truncation keeps
 * the most significant octets of the full T (section 6.2 step 7). msg may be
 * NULL when msg_len is 0. The tag is written last, so it may overlap key or
 * msg. The context and full tag on the stack are wiped before return.
 * @return TC_OK, or TC_ERROR for a NULL key or tag, a NULL msg with a nonzero
 *         length, a tag length outside the range, or a key init or cipher
 *         failure. Every failure leaves tag unchanged.
 */
TC_status TC_AES_CMAC(TC_bytes key, TC_bytes msg, TC_buffer tag);
#endif

#if TC_AES_CMAC_VERIFY_MASK
/** Recompute the CMAC and compare tag_len bytes in constant time
 * (SP 800-38B section 6.3), with the same length range as TC_AES_CMAC.
 * @return TC_OK when the tag matches, TC_MISMATCH when it differs, or
 *         TC_ERROR as for TC_AES_CMAC. */
TC_status TC_AES_CMAC_verify(TC_bytes key, TC_bytes msg, TC_bytes tag);
#endif

#if TC_AES_CMAC_GENERATE_ONESHOT_MASK
/** Short-tag AES-CMAC and verify. tag_len must be in 1..TC_MIN_TAG_LEN - 1.
 * Use them only when the protocol fixes the short tag and limits failed
 * verifications for the key (SP 800-38B Appendix A.2). Status values follow
 * TC_AES_CMAC and TC_AES_CMAC_verify. */
TC_status TC_AES_CMAC_short_tag(TC_bytes key, TC_bytes msg, TC_buffer tag);
#endif
#if TC_AES_CMAC_VERIFY_MASK
/** Compare a truncated CMAC using the short-tag policy. Fix the expected length in the
 * protocol. */
TC_status TC_AES_CMAC_verify_short_tag(TC_bytes key, TC_bytes msg, TC_bytes tag);
#endif
#endif

#if TC_AES_CMAC_STREAM_MASK
/*
 * Streaming AES-CMAC (SP 800-38B sections 6.1 and 6.2). The most recent
 * block is held back in buf so that *_final can apply K1 (complete) or K2
 * (padded) to the true last block. *_final always emits the full
 * TC_AES_CMAC_TAG_MAX bytes. Callers may truncate the tag. Argument errors
 * leave the context unchanged. Otherwise *_final wipes it, on success and on
 * failure. Call *_init again before reuse.
 *
 * *_set_iv replaces the all-zero initial chaining value of SP 800-38B with a
 * caller-supplied block, which mac holds until the first data arrives. This
 * chained CMAC is defined by this library: for a nonempty message M it equals
 * CMAC over D_K(iv) || M, so its forgery resistance follows from CMAC's, and
 * with no data at all final yields E_K(iv XOR K2 XOR 10*). An all-zero iv
 * reproduces plain CMAC. The verifier must derive iv from its own state, such
 * as the previous full tag of the same session. A value chosen by the peer
 * removes the security argument, and a key that also drives CBC lets a known
 * (P, E_K(P)) pair turn set_iv(E_K(P)) into a tag over P || M, so the caller
 * keeps MAC and cipher keys separate. See docs/api.md, Chained CMAC.
 */
/** Expanded AES key and partial block for one incremental CMAC calculation. */
struct TC_AES_CMAC_ctx {
#if TC_AES_CMAC_FIXED_STREAM
  struct TC_AES_key_ctx key;
#else
  uint8_t round_key[TC_AES_MAX_SCHEDULE_BYTES(TC_AES_CMAC_STREAM_MASK)];
  uint8_t rounds;
#endif
  uint8_t k1[TC_AES_BLOCKLEN];
  uint8_t mac[TC_AES_BLOCKLEN];
  uint8_t buf[TC_AES_BLOCKLEN];
  uint8_t buf_len;
  uint8_t active;
};

#endif

#if TC_ENABLE_AES && TC_AES_CMAC_GENERATE_STREAM_MASK
/** init keys ctx and derives the subkeys. key uses a configured width and
 * must be disjoint from ctx. It returns TC_OK, or TC_ERROR for a NULL
 * argument, an overlap or a key init failure. A NULL ctx, or a key inside
 * ctx, leaves ctx unchanged, and every other failure leaves ctx wiped.
 * set_iv loads the 16-byte chaining value iv, which must be disjoint from
 * ctx. Call it after init, or after an earlier set_iv, and before the first
 * update that carries data. An empty update keeps the state. It returns
 * TC_OK, or TC_ERROR with ctx unchanged for a NULL argument, another length,
 * an overlap, a context without a key, or a context that has absorbed data.
 * update absorbs data, which may be NULL when len is 0. It returns TC_OK, or
 * TC_ERROR with ctx unchanged for a NULL ctx, a NULL data with a nonzero len,
 * data that overlaps ctx, or a context without a key. A cipher failure
 * clears ctx.
 * final writes the 16-byte tag, which must be disjoint from ctx. It returns
 * TC_OK, or TC_ERROR with ctx unchanged for a NULL argument, an overlap or a
 * context without a key. Otherwise final wipes ctx.
 * ctx_clear wipes ctx and ignores NULL. */
TC_status TC_AES_CMAC_init(struct TC_AES_CMAC_ctx* ctx, TC_bytes key);
/** Set the chaining value after initialization and before the first nonempty update. Supply
 * one full cipher block. */
TC_status TC_AES_CMAC_set_iv(struct TC_AES_CMAC_ctx* ctx, TC_bytes iv);
/** Append another message fragment to the current CMAC. Keep input disjoint from the context. */
TC_status TC_AES_CMAC_update(struct TC_AES_CMAC_ctx* ctx, TC_bytes data);
/** Finish the message and write the CMAC tag to a separate output buffer. */
TC_status TC_AES_CMAC_final(struct TC_AES_CMAC_ctx* ctx, TC_buffer tag);
/** Wipe the AES CMAC state before releasing or reusing its storage. */
void TC_AES_CMAC_ctx_clear(struct TC_AES_CMAC_ctx* ctx);
#endif

#endif

#if TC_AES_ENABLE_SIV

/* RFC 5297 SIV-AES: key is two equal AES keys concatenated (CMAC || CTR). */
#define TC_AES_SIV_KEYLEN (TC_AES_KEYLEN * 2)
#define TC_AES_SIV_V_LEN TC_AES_BLOCKLEN
/* RFC §7: at most 126 associated-data components (plaintext is the last S2V input). */
#define TC_AES_SIV_MAX_AD 126u

#if TC_ENABLE_AES
#if TC_AES_SIV_SEAL_MASK
/**
 * One-shot SIV (RFC 5297 sections 2.6 and 2.7). Follows the one-shot AEAD
 * contract above. The key is the S2V CMAC key followed by the CTR key. The
 * keys have equal length and use a width configured for this direction.
 * Associated data is an array of 0..TC_AES_SIV_MAX_AD spans, read in
 * place (empty components are valid). ad may be NULL when ad_count is 0.
 * The key, ad array and every AD span must be disjoint from the text output.
 * Decrypt reads the CMAC key and AD after writing candidate plaintext.
 * Ciphertext length equals plaintext length. v is the 16-byte synthetic IV, written by encrypt
 * only on success and read by decrypt. v may alias plaintext when ciphertext
 * is distinct. Any overlap between v and the text output returns TC_ERROR.
 * Decrypt writes candidate plaintext, then verifies. A mismatch returns
 * TC_MISMATCH and wipes the output.
 */
TC_status TC_AES_SIV_encrypt(TC_bytes key, const TC_bytes* ad, size_t ad_count, TC_bytes plaintext,
                             TC_buffer v, TC_buffer ciphertext);
#endif
#if TC_AES_SIV_OPEN_MASK
/** Open a message with its synthetic IV and ordered associated data. Keep each associated
 * data string separate and use plaintext only on TC_OK. */
TC_status TC_AES_SIV_decrypt(TC_bytes key, const TC_bytes* ad, size_t ad_count, TC_bytes v,
                             TC_bytes ciphertext, TC_buffer plaintext);
#endif
#endif

#endif

#ifdef __cplusplus
}
#endif

#endif /* TINY_CRYPTO_AES_H_ */
