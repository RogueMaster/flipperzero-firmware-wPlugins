/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Shared Merkle-Damgard hash and HMAC core. Each algorithm supplies one
 * descriptor with its block geometry, compression function, digest
 * serializer and typed views of its public contexts. The core owns buffering,
 * padding, length limits, keyed-state checks, HMAC key handling and wiping. */
#ifndef TC_HASH_CORE_INTERNAL_H_
#define TC_HASH_CORE_INTERNAL_H_

#include <tiny_crypto/common.h>
#include "hash_stream_internal.h"

#define TC_HASH_CORE_ENABLED                                                                       \
  (TC_ENABLE_MD5 || TC_ENABLE_SHA1 || TC_ENABLE_SHA224 || TC_ENABLE_SHA256 || TC_ENABLE_SHA384 ||  \
   TC_ENABLE_SHA512)

/* Protocol callers use the same one-shot helper with private digest engines. */
#define TC_HASH_CORE_ONESHOT                                                                       \
  (TC_MD5_PUBLIC_ONESHOT || TC_SHA1_PUBLIC_ONESHOT || TC_SHA224_PUBLIC_ONESHOT ||                  \
   TC_SHA256_PUBLIC_ONESHOT || TC_SHA384_PUBLIC_ONESHOT || TC_SHA512_PUBLIC_ONESHOT ||             \
   TC_PIV_SM_CORE || (TC_PIV_CVC_NEEDS_INTERMEDIATE && TC_EC_CVC_VALIDATE_MASK) ||                 \
   TC_ENABLE_TWIC_NEXGEN_KEY_PROOF)

#define TC_HMAC_DRBG_PROVIDER TC_DRBG_HAVE_HMAC
#define TC_HMAC_NEED_RESUME_PARTS (TC_HKDF_HAS_EXPAND || TC_ENABLE_PBKDF2 || TC_HMAC_DRBG_PROVIDER)
#define TC_HMAC_NEED_KEYED_SNAPSHOT (TC_HMAC_NEED_RESUME_PARTS || TC_KBKDF_HAVE_HMAC)
#define TC_HMAC_NEED_MULTIPART                                                                     \
  (TC_HKDF_HAS_EXTRACT || TC_HMAC_DRBG_PROVIDER || TC_EC_SIGN_RFC6979_SUPPORTED)
#define TC_HMAC_CORE_FOR(hash)                                                                     \
  (TC_ENABLE_##hash &&                                                                             \
   (TC_HMAC_CAN_GENERATE(hash) || TC_HMAC_CAN_VERIFY(hash) || TC_HKDF_FOR_HASH(hash) ||            \
    TC_ENABLE_PBKDF2 || TC_DRBG_HMAC_FOR(hash) || TC_KBKDF_HMAC_HASH(hash) ||                      \
    (TC_EC_SIGN_RFC6979_MASK & TC_EC_CURVE_SELECTION(TC_EC_RFC6979_##hash##_CURVES))))
#define TC_HMAC_CORE_ENABLED                                                                       \
  (TC_HMAC_CORE_FOR(SHA1) || TC_HMAC_CORE_FOR(SHA224) || TC_HMAC_CORE_FOR(SHA256) ||               \
   TC_HMAC_CORE_FOR(SHA384) || TC_HMAC_CORE_FOR(SHA512))
#define TC_HMAC_PUBLIC_GENERATE_ONESHOT                                                            \
  (TC_HMAC_CAN_GENERATE_ONESHOT(SHA1) || TC_HMAC_CAN_GENERATE_ONESHOT(SHA224) ||                   \
   TC_HMAC_CAN_GENERATE_ONESHOT(SHA256) || TC_HMAC_CAN_GENERATE_ONESHOT(SHA384) ||                 \
   TC_HMAC_CAN_GENERATE_ONESHOT(SHA512))
#define TC_HMAC_PUBLIC_VERIFY                                                                      \
  (TC_HMAC_CAN_VERIFY(SHA1) || TC_HMAC_CAN_VERIFY(SHA224) || TC_HMAC_CAN_VERIFY(SHA256) ||         \
   TC_HMAC_CAN_VERIFY(SHA384) || TC_HMAC_CAN_VERIFY(SHA512))

/* Largest block and digest over the enabled algorithms. */
#if TC_ENABLE_SHA384 || TC_ENABLE_SHA512
#define TC_HASH_CORE_MAX_BLOCK 128u
#define TC_HASH_CORE_MAX_DIGEST 64u
#else
#define TC_HASH_CORE_MAX_BLOCK 64u
#define TC_HASH_CORE_MAX_DIGEST 32u
#endif

#if TC_HASH_CORE_ENABLED

/* Borrowed pointers into one public hash context. context and size cover the
 * whole object for argument checks and wiping. */
typedef struct {
  void* context;
  size_t size;
  uint64_t* count;
  void* state;
  uint8_t* used;
  uint8_t* active;
  uint8_t* buffer;
} tc_hash_view;

/* An HMAC context holds its inner hash context and the outer chaining state
 * after the opad block. context and size cover the whole HMAC object. */
typedef struct {
  tc_hash_view inner;
  void* outer_state;
  void* context;
  size_t size;
} tc_hmac_view;

/* Every public hash context names its fields count, state, buf_len, active and
 * buf, and every HMAC context names them inner and outer_state. */
#define TC_HASH_VIEW(ctx)                                                                          \
  ((tc_hash_view){(ctx), sizeof *(ctx), &(ctx)->count, (ctx)->state, &(ctx)->buf_len,              \
                  &(ctx)->active, (ctx)->buf})
#define TC_HMAC_VIEW(ctx)                                                                          \
  ((tc_hmac_view){TC_HASH_VIEW(&(ctx)->inner), (ctx)->outer_state, (ctx), sizeof *(ctx)})

/* One descriptor per enabled algorithm. The per-algorithm file owns the
 * compression function, the initial chaining values and the digest word
 * order. The core treats the chaining state as opaque bytes. */
typedef struct {
  uint8_t block_bytes;        /* 64 or 128 */
  uint8_t length_bytes;       /* 8 or 16: size of the padded bit-length field */
  uint8_t digest_bytes;       /* SHA-224 and SHA-384 truncate the state */
  uint8_t state_bytes;        /* chaining state size, 16 to 64 */
  uint8_t length_encoding;    /* tc_hash_length_encoding: big-endian SHA, little-endian MD5 */
  uint64_t max_message_bytes; /* bit length must fit the padded length field */
  void (*state_init)(void* state);
  tc_hash_block_fn compress; /* compress(state, block) */
  void (*digest_out)(const void* state, uint8_t* digest);
  tc_hash_view (*view)(void* context);      /* build TC_HASH_VIEW for the typed context */
  tc_hmac_view (*hmac_view)(void* context); /* NULL when HMAC is disabled */
} tc_hash_algorithm_info;

/* AVR builds keep descriptors in program memory, and the core copies one out
 * per public call. Define descriptors with this storage class. */
#if defined(__AVR__) && TC_AVR_PROGMEM
#include <avr/pgmspace.h>
#define TC_HASH_INFO_STORAGE PROGMEM
#else
#define TC_HASH_INFO_STORAGE
#endif

/* Descriptors for the enabled SHA algorithms, defined in hash.c and sha512.c. */
#if TC_ENABLE_SHA1
extern const tc_hash_algorithm_info tc_sha1_info TC_HASH_INFO_STORAGE;
#endif
#if TC_ENABLE_SHA224
extern const tc_hash_algorithm_info tc_sha224_info TC_HASH_INFO_STORAGE;
#endif
#if TC_ENABLE_SHA256
extern const tc_hash_algorithm_info tc_sha256_info TC_HASH_INFO_STORAGE;
#endif
#if TC_ENABLE_SHA384
extern const tc_hash_algorithm_info tc_sha384_info TC_HASH_INFO_STORAGE;
#endif
#if TC_ENABLE_SHA512
extern const tc_hash_algorithm_info tc_sha512_info TC_HASH_INFO_STORAGE;
#endif

/* Descriptor for a run-time selected SHA algorithm, or NULL when the
 * algorithm is unknown or disabled. Pass the result to the core functions
 * below with a TC_hash_context or TC_HMAC_context. */
const tc_hash_algorithm_info* tc_hash_core_lookup(TC_hash_algorithm algorithm);

/* Sizes read from a stored descriptor. */
size_t tc_hash_core_digest_bytes(const tc_hash_algorithm_info* info);

/* Plain hashes. info points at a TC_HASH_INFO_STORAGE descriptor and context
 * at the matching public context type.
 *
 * A context is live from a successful init until final or clear. init wipes
 * the whole context first, so it also restarts a live context. update accepts
 * length 0 with a NULL pointer, and data must stay clear of the context.
 * update returns TC_ERROR for NULL or overlapping arguments, an inactive
 * context, or a total length past max_message_bytes, and leaves the context
 * unchanged in each case. final writes digest_bytes and consumes the context
 * by wiping it. The digest must stay clear of the context. clear wipes the
 * context and accepts NULL. */
TC_status tc_hash_core_init(const tc_hash_algorithm_info* info, void* context);
TC_status tc_hash_core_update(const tc_hash_algorithm_info* info, void* context,
                              const uint8_t* data, size_t length);
/* Validate and absorb borrowed parts in order. Invalid spans leave a live
 * context unchanged, so callers never commit a partial logical message. */
TC_status tc_hash_core_update_parts(const tc_hash_algorithm_info* info, void* context,
                                    const TC_bytes* parts, size_t count);
TC_status tc_hash_core_final(const tc_hash_algorithm_info* info, void* context, uint8_t* digest);
void tc_hash_core_clear(const tc_hash_algorithm_info* info, void* context);
#if TC_HASH_CORE_ONESHOT
/* One-shot hash through init, update and final. workspace is the caller's
 * typed context, so the stack holds one context for any algorithm. Once the
 * arguments pass their checks, workspace is wiped before return. */
TC_status tc_hash_core_digest(const tc_hash_algorithm_info* info, void* workspace, TC_bytes data,
                              uint8_t* digest);
#endif

#if TC_HMAC_CORE_ENABLED
/* HMAC (FIPS 198-1) over the same descriptor. init wipes the HMAC context,
 * hashes keys longer than one block in the inner context, then stores the
 * inner state after K0 ^ ipad and the outer chaining state after K0 ^ opad.
 * The key block is wiped before return, and a failed init leaves the context
 * wiped and inactive. update and final follow the plain-hash rules above.
 * final computes H((K0 ^ opad) || inner digest) from the saved outer state
 * and writes digest_bytes. */
TC_status tc_hmac_core_init(const tc_hash_algorithm_info* info, void* context, const uint8_t* key,
                            size_t key_length);
TC_status tc_hmac_core_update(const tc_hash_algorithm_info* info, void* context,
                              const uint8_t* data, size_t length);
TC_status tc_hmac_core_final(const tc_hash_algorithm_info* info, void* context, uint8_t* tag);
void tc_hmac_core_clear(const tc_hash_algorithm_info* info, void* context);
#if TC_HMAC_NEED_MULTIPART
/* Full-length HMAC(key, parts...) into tag using context as scratch. Every
 * part is read before tag is written, so tag may alias the key or a part.
 * context is wiped before return, and tag is unchanged on failure. */
TC_status tc_hmac_core_parts(const tc_hash_algorithm_info* info, void* context, const uint8_t* key,
                             size_t key_length, const TC_bytes* parts, size_t count, uint8_t* tag);
#endif
#if TC_HMAC_NEED_KEYED_SNAPSHOT
/* Keyed snapshots. A freshly keyed HMAC context is described by its inner
 * and outer chaining states, 2 * state_bytes in all, which is twice the size
 * of the context's outer_state member. save copies them out of a context that
 * init just keyed, and restore rebuilds a live context from them, so one
 * snapshot serves many messages without a second context. The snapshot is
 * secret. The caller wipes it. */
void tc_hmac_core_save(const tc_hash_algorithm_info* info, void* context, uint8_t* keyed);
void tc_hmac_core_restore(const tc_hash_algorithm_info* info, void* context, const uint8_t* keyed);
#endif
#if TC_HMAC_NEED_RESUME_PARTS
/* Restore context from a keyed snapshot, absorb the parts and write the
 * full tag. keyed is unchanged. context is wiped before return. */
TC_status tc_hmac_core_resume_parts(const tc_hash_algorithm_info* info, const uint8_t* keyed,
                                    void* context, const TC_bytes* parts, size_t count,
                                    uint8_t* tag);
#endif
#endif

#if TC_HMAC_PUBLIC_GENERATE_ONESHOT
/* One-shot HMAC truncated to tag.capacity bytes. Default entry points require
 * TC_HMAC_MIN_TAG_LEN_FOR(digest_bytes)..digest_bytes (RFC 2104 section 5),
 * while explicit short-tag entry points require TC_HASH_MAC_MIN_TAG_LEN..that
 * minimum - 1 (SP 800-107 Rev. 1 section 5.3.3). workspace is
 * the caller's HMAC context and is wiped after argument validation. */
TC_status tc_hmac_core_digest(const tc_hash_algorithm_info* info, void* workspace, TC_bytes key,
                              TC_bytes message, TC_buffer tag, uint8_t* full, int short_tag);
#endif
#if TC_HMAC_PUBLIC_VERIFY
/* Recompute a tag of tag.length bytes and compare it with TC_ct_equal.
 * Returns TC_OK on a match, TC_MISMATCH otherwise, and TC_ERROR for invalid
 * arguments. The computed tag is wiped before return. */
TC_status tc_hmac_core_verify(const tc_hash_algorithm_info* info, void* workspace, TC_bytes key,
                              TC_bytes message, TC_bytes tag, uint8_t* full, int short_tag);
#endif

/* Public wrappers for one algorithm. NAME is the public name (SHA256) and
 * name selects its descriptor (tc_sha256_info). */
#define TC_HASH_DEFINE_STREAM(NAME, name)                                                          \
  TC_status TC_##NAME##_init(struct TC_##NAME##_ctx* ctx)                                          \
  {                                                                                                \
    return tc_hash_core_init(&tc_##name##_info, ctx);                                              \
  }                                                                                                \
  TC_status TC_##NAME##_update(struct TC_##NAME##_ctx* ctx, TC_bytes data)                         \
  {                                                                                                \
    return tc_hash_core_update(&tc_##name##_info, ctx, data.data, data.length);                    \
  }                                                                                                \
  TC_status TC_##NAME##_final(struct TC_##NAME##_ctx* ctx, uint8_t digest[TC_##NAME##_DIGESTLEN])  \
  {                                                                                                \
    return tc_hash_core_final(&tc_##name##_info, ctx, digest);                                     \
  }                                                                                                \
  void TC_##NAME##_ctx_clear(struct TC_##NAME##_ctx* ctx)                                          \
  {                                                                                                \
    tc_hash_core_clear(&tc_##name##_info, ctx);                                                    \
  }

#define TC_HASH_DEFINE_ONESHOT(NAME, name)                                                         \
  TC_status TC_##NAME##_digest(TC_bytes data, uint8_t digest[TC_##NAME##_DIGESTLEN])               \
  {                                                                                                \
    struct TC_##NAME##_ctx ctx;                                                                    \
    return tc_hash_core_digest(&tc_##name##_info, &ctx, data, digest);                             \
  }

#define TC_HMAC_DEFINE_GENERATE_STREAM(NAME, name)                                                 \
  TC_status TC_HMAC_##NAME##_init(struct TC_HMAC_##NAME##_ctx* ctx, TC_bytes key)                  \
  {                                                                                                \
    return tc_hmac_core_init(&tc_##name##_info, ctx, key.data, key.length);                        \
  }                                                                                                \
  TC_status TC_HMAC_##NAME##_update(struct TC_HMAC_##NAME##_ctx* ctx, TC_bytes data)               \
  {                                                                                                \
    return tc_hmac_core_update(&tc_##name##_info, ctx, data.data, data.length);                    \
  }                                                                                                \
  TC_status TC_HMAC_##NAME##_final(struct TC_HMAC_##NAME##_ctx* ctx,                               \
                                   uint8_t tag[TC_##NAME##_DIGESTLEN])                             \
  {                                                                                                \
    return tc_hmac_core_final(&tc_##name##_info, ctx, tag);                                        \
  }                                                                                                \
  void TC_HMAC_##NAME##_ctx_clear(struct TC_HMAC_##NAME##_ctx* ctx)                                \
  {                                                                                                \
    tc_hmac_core_clear(&tc_##name##_info, ctx);                                                    \
  }

#define TC_HMAC_DEFINE_GENERATE_ONESHOT(NAME, name)                                                \
  TC_status TC_HMAC_##NAME##_digest(TC_bytes key, TC_bytes message, TC_buffer tag)                 \
  {                                                                                                \
    struct TC_HMAC_##NAME##_ctx ctx;                                                               \
    uint8_t full[TC_##NAME##_DIGESTLEN];                                                           \
    return tc_hmac_core_digest(&tc_##name##_info, &ctx, key, message, tag, full, 0);               \
  }                                                                                                \
  TC_status TC_HMAC_##NAME##_digest_short_tag(TC_bytes key, TC_bytes message, TC_buffer tag)       \
  {                                                                                                \
    struct TC_HMAC_##NAME##_ctx ctx;                                                               \
    uint8_t full[TC_##NAME##_DIGESTLEN];                                                           \
    return tc_hmac_core_digest(&tc_##name##_info, &ctx, key, message, tag, full, 1);               \
  }

#define TC_HMAC_DEFINE_VERIFY(NAME, name)                                                          \
  TC_status TC_HMAC_##NAME##_verify(TC_bytes key, TC_bytes message, TC_bytes tag)                  \
  {                                                                                                \
    struct TC_HMAC_##NAME##_ctx ctx;                                                               \
    uint8_t full[TC_##NAME##_DIGESTLEN];                                                           \
    return tc_hmac_core_verify(&tc_##name##_info, &ctx, key, message, tag, full, 0);               \
  }                                                                                                \
  TC_status TC_HMAC_##NAME##_verify_short_tag(TC_bytes key, TC_bytes message, TC_bytes tag)        \
  {                                                                                                \
    struct TC_HMAC_##NAME##_ctx ctx;                                                               \
    uint8_t full[TC_##NAME##_DIGESTLEN];                                                           \
    return tc_hmac_core_verify(&tc_##name##_info, &ctx, key, message, tag, full, 1);               \
  }

/* Serialize the leading words of a chaining state into digest. These are the
 * digest_out helpers: SHA-1/SHA-224/SHA-256 use big-endian 32-bit words,
 * SHA-384/SHA-512 big-endian 64-bit words, MD5 little-endian 32-bit words.
 * Truncated variants pass fewer words than the state holds. */
void tc_hash_store_be32_words(uint8_t* digest, const void* state, size_t words);
void tc_hash_store_be64_words(uint8_t* digest, const void* state, size_t words);
void tc_hash_store_le32_words(uint8_t* digest, const void* state, size_t words);

#endif /* TC_HASH_CORE_ENABLED */
#endif
