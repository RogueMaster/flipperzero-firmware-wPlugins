/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* RSA wrappers for rsa.h.
 * Contracts, statuses and lifetimes follow the C header. Conventions:
 * docs/cpp.md. Library-wide contracts: docs/api.md. */
#ifndef TINY_CRYPTO_RSA_HPP_
#define TINY_CRYPTO_RSA_HPP_

#ifndef __cplusplus
#error Do not include rsa.hpp in a C project, include rsa.h instead
#endif

#include <tiny_crypto/common.hpp>
#include <tiny_crypto/rsa.h>
#if TC_ENABLE_RSA

namespace tiny_crypto {
typedef ::TC_RSA_result rsa_result;
typedef ::TC_RSA_public_key rsa_public_key;
typedef ::TC_RSA_private_key rsa_private_key;
typedef ::TC_RSA_crt rsa_crt;
typedef ::TC_RSA_crt_output rsa_crt_output;
typedef ::TC_RSA_workspace rsa_workspace;
typedef ::TC_RSA_execution rsa_execution;
typedef ::TC_RSA_v15_options rsa_v15_options;
typedef ::TC_RSA_pss_options rsa_pss_options;
typedef ::TC_RSA_oaep_options rsa_oaep_options;
typedef ::TC_RSA_keygen_output rsa_keygen_output;
typedef ::TC_RSA_keygen_limits rsa_keygen_limits;
typedef ::TC_RSA_keygen_state rsa_keygen_state;
typedef ::TC_RSA_prepared_public_key rsa_prepared_public_key;

/** The returned view borrows the caller's array. */
template <size_t N>
TC_CPP_NODISCARD inline rsa_workspace rsa_workspace_for(TC_RSA_word (&words)[N]) noexcept
{
  rsa_workspace workspace = {words, N};
  return workspace;
}

/** Sizing and preflight helpers. rsa_workspace_words returns the limbs an
 * operation needs at a modulus size in bits, or 0 for an unsupported size or
 * operation. The *_work helpers return the exact work units of one successful
 * call as documented in rsa.h, or 0 for rejected parameters. */
TC_CPP_NODISCARD inline size_t rsa_workspace_words(TC_RSA_operation operation, size_t bits) noexcept
{
  return ::TC_RSA_workspace_words(operation, bits);
}

/** Return 1 when bits names a supported modulus size, otherwise 0. */
TC_CPP_NODISCARD inline bool rsa_modulus_supported(size_t bits) noexcept
{
  return ::TC_RSA_modulus_supported(bits) != 0;
}

#if TC_RSA_GENERATE_MASK
/** TC_RSA_keygen_step_work. */
TC_CPP_NODISCARD inline uint32_t rsa_keygen_step_work(size_t bits) noexcept
{
  return ::TC_RSA_keygen_step_work(bits);
}

/** Begin generating a two-prime RSA key with e = 65537 and d = e^-1 mod LCM(p-1, q-1) under
 * FIPS 186-5 appendices A.1.1 and A.1.3, with probable primes from 65 Miller-Rabin rounds
 * each (appendix B.3.1). */
TC_CPP_NODISCARD inline rsa_result rsa_keygen_init(rsa_keygen_state& state, size_t bits,
                                                   const rsa_keygen_output& output,
                                                   rsa_keygen_limits limits,
                                                   const rsa_workspace& workspace) noexcept
{
  return ::TC_RSA_keygen_init(&state, bits, &output, limits, &workspace);
}

/** Advance key generation by at most work.remaining units. Return TC_RSA_IN_PROGRESS when
 * more work is needed, with work reduced by the units completed. */
TC_CPP_NODISCARD inline rsa_result rsa_keygen_step(rsa_keygen_state& state, TC_random_source random,
                                                   TC_RSA_cancel_fn cancel, void* cancel_context,
                                                   TC_work_budget& work) noexcept
{
  return ::TC_RSA_keygen_step(&state, random, cancel, cancel_context, &work);
}

/** Wipe the state and active scratch when abandoning key generation. The caller owns the
 * output buffers. */
inline void rsa_keygen_clear(rsa_keygen_state& state) noexcept
{
  ::TC_RSA_keygen_clear(&state);
}
#endif

#if TC_RSA_PUBLIC_EXP_MASK
/** One public operation: 16*modulus_bytes + 16*exponent_bytes + 4. */
TC_CPP_NODISCARD inline uint32_t rsa_public_work(const rsa_public_key& key) noexcept
{
  return ::TC_RSA_public_work(&key);
}
#endif

#if TC_RSA_RAW_PUBLIC_MASK
/** Raw RSA over one formatted representative (RFC 8017 sections 5.1 and 5.2).
 * The output needs the modulus length. A shorter buffer returns TC_RSA_LIMIT
 * and an input at or above the modulus returns TC_RSA_INVALID. Output is
 * written only on TC_RSA_OK. The array overloads take the capacity from the
 * array. rsa.h documents the workspace, blinding and work contracts. */
TC_CPP_NODISCARD inline rsa_result rsa_raw_public(const rsa_public_key& key, bytes input,
                                                  const rsa_workspace& workspace, buffer output,
                                                  TC_work_budget& work) noexcept
{
  return ::TC_RSA_raw_public(&key, input, output, &workspace, &work);
}

/** Apply the RSA public exponent to a single representative without adding or checking
 * padding. */
template <size_t N>
TC_CPP_NODISCARD inline rsa_result
rsa_raw_public(const rsa_public_key& key, bytes input, const rsa_workspace& workspace,
               uint8_t (&output)[N], TC_work_budget& work) noexcept
{
  return rsa_raw_public(key, input, workspace, buffer{output, N}, work);
}
#endif

#if TC_RSA_ENABLE_USE || TC_RSA_ENCODE_V15_MASK || TC_RSA_VERIFY_V15_MASK ||                       \
    TC_RSA_VERIFY_V15_PREPARED_MASK || TC_RSA_SIGN_V15_MASK
/** EMSA-PKCS1-v1_5 cost in work units, including when used for signing or verification. */
TC_CPP_NODISCARD inline uint32_t rsa_encode_v15_work(const rsa_v15_options& options,
                                                     size_t modulus_bytes) noexcept
{
  return ::TC_RSA_encode_v15_work(&options, modulus_bytes);
}
#endif

#if TC_RSA_ENCODE_V15_MASK
/** Encode a precomputed digest with EMSA-PKCS1-v1_5 (RFC 8017 section 9.2) for a card or
 * hardware provider that performs the private operation. encoded.capacity is the modulus
 * size, 128, 256, 384 or 512 bytes, and the whole buffer is written. */
TC_CPP_NODISCARD inline rsa_result rsa_encode_v15_digest(const rsa_v15_options& options,
                                                         bytes digest, buffer encoded,
                                                         TC_work_budget& work) noexcept
{
  return ::TC_RSA_encode_v15_digest(&options, digest, encoded, &work);
}

/** Encode a digest for PKCS #1 v1.5 signing. Size the output to the modulus. */
template <size_t N>
TC_CPP_NODISCARD inline rsa_result rsa_encode_v15_digest(const rsa_v15_options& options,
                                                         bytes digest, uint8_t (&encoded)[N],
                                                         TC_work_budget& work) noexcept
{
  buffer output = {encoded, N};
  return rsa_encode_v15_digest(options, digest, output, work);
}
#endif

#if TC_RSA_PREPARE_PUBLIC_MASK
/** One public operation with the setup's cached R^2: 16*exponent_bytes + 4. Preparing the
 * setup costs 16*modulus_bytes + 1. */
TC_CPP_NODISCARD inline uint32_t
rsa_prepared_public_work(const rsa_prepared_public_key& setup) noexcept
{
  return ::TC_RSA_prepared_public_work(&setup);
}
#endif

#if TC_RSA_VERIFY_V15_MASK
/** Verification work for a key and hash, or zero if unavailable. */
TC_CPP_NODISCARD inline uint32_t rsa_verify_v15_work(const rsa_public_key& key,
                                                     const rsa_v15_options& options) noexcept
{
  return ::TC_RSA_verify_v15_work(&key, &options);
}

/** Verify a precomputed SHA-1, SHA-224, SHA-256, SHA-384 or SHA-512 digest with
 * RSASSA-PKCS1-v1_5 (RFC 8017 section 8.2.2): RSAVP1 and an exact comparison of the whole
 * encoded message. */
TC_CPP_NODISCARD inline rsa_result rsa_verify_v15_digest(const rsa_public_key& key,
                                                         const rsa_v15_options& options,
                                                         bytes digest, bytes signature,
                                                         const rsa_workspace& workspace,
                                                         TC_work_budget& work) noexcept
{
  return ::TC_RSA_verify_v15_digest(&key, &options, digest, signature, &workspace, &work);
}
#endif

#if TC_RSA_PREPARE_PUBLIC_MASK
/** Prepare a borrowed public key for repeated v1.5 or PSS verification by caching R^2 mod n.
 * Size cache and scratch with TC_RSA_PREPARE_CACHE_WORDS and TC_RSA_PREPARE_WORKSPACE_WORDS. */
TC_CPP_NODISCARD inline rsa_result rsa_prepare_public_key(rsa_prepared_public_key& setup,
                                                          const rsa_public_key& key,
                                                          const rsa_workspace& cache,
                                                          const rsa_workspace& scratch,
                                                          TC_work_budget& work) noexcept
{
  return ::TC_RSA_prepare_public_key(&setup, &key, &cache, &scratch, &work);
}

/** Wipe the setup. The caller-owned R^2 cache contains only public data and is left
 * untouched. */
inline void rsa_prepared_public_key_clear(rsa_prepared_public_key& setup) noexcept
{
  ::TC_RSA_prepared_public_key_clear(&setup);
}
#endif

#if TC_RSA_VERIFY_V15_PREPARED_MASK
/** Verification work for an initialized setup, or zero if unavailable. */
TC_CPP_NODISCARD inline uint32_t
rsa_verify_v15_prepared_work(const rsa_prepared_public_key& setup,
                             const rsa_v15_options& options) noexcept
{
  return ::TC_RSA_verify_v15_prepared_work(&setup, &options);
}

/** Verify with an initialized setup whose borrowed key and cache storage stay unchanged.
 * Verification workspace and all inputs must be separate from the setup and its cache. */
TC_CPP_NODISCARD inline rsa_result rsa_verify_v15_prepared(const rsa_prepared_public_key& setup,
                                                           const rsa_v15_options& options,
                                                           bytes digest, bytes signature,
                                                           const rsa_workspace& workspace,
                                                           TC_work_budget& work) noexcept
{
  return ::TC_RSA_verify_v15_prepared(&setup, &options, digest, signature, &workspace, &work);
}
#endif

#if TC_RSA_PRIVATE_EXP_MASK
/** One private operation with at most attempts blinding requests, attempts from 1. Full width
 * costs 32*modulus_bytes + 32*exponent_bytes + 8, and a key with key.crt set costs
 * 48*modulus_bytes + 32*exponent_bytes + 12. */
TC_CPP_NODISCARD inline uint32_t rsa_private_work(const rsa_private_key& key,
                                                  size_t attempts) noexcept
{
  return ::TC_RSA_private_work(&key, attempts);
}
#endif

#if TC_RSA_RAW_PRIVATE_MASK
/** Apply the private exponent to one RSA representative. This primitive performs no signature
 * or encryption padding. */
TC_CPP_NODISCARD inline rsa_result rsa_raw_private(const rsa_public_key& key,
                                                   bytes private_exponent, bytes input,
                                                   const rsa_workspace& workspace, buffer output,
                                                   rsa_execution& execution) noexcept
{
  return ::TC_RSA_raw_private(&key, private_exponent, input, output, &workspace, &execution);
}

/** Apply the private exponent to one representative. Use the scheme-specific wrapper for
 * signing or decryption. */
template <size_t N>
TC_CPP_NODISCARD inline rsa_result
rsa_raw_private(const rsa_public_key& key, bytes private_exponent, bytes input,
                const rsa_workspace& workspace, uint8_t (&output)[N],
                rsa_execution& execution) noexcept
{
  return rsa_raw_private(key, private_exponent, input, workspace, buffer{output, N}, execution);
}
#endif

#if TC_RSA_VALIDATE_KEY_MASK
/** Full work for private-key validation, or 0 for a disabled width, too few RNG requests per
 * factor, or a cost that exceeds the budget type. */
TC_CPP_NODISCARD inline uint32_t rsa_validation_work(size_t bits, size_t attempts) noexcept
{
  return ::TC_RSA_validation_work(bits, attempts);
}

/** True for an odd exponent with 2^16 < e < 2^256 (FIPS 186-5 A.1.1). */
TC_CPP_NODISCARD inline bool rsa_exponent_in_fips_range(bytes exponent) noexcept
{
  return ::TC_RSA_exponent_in_fips_range(exponent) != 0;
}
#endif

#if TC_RSA_VALIDATE_KEY_MASK
/** Validate two-prime RSA components at 1024, 2048, 3072 or 4096 bits. */
TC_CPP_NODISCARD inline rsa_result
rsa_validate_private_key(const rsa_private_key& key, const rsa_workspace& workspace,
                         rsa_execution& execution,
                         TC_RSA_exponent_policy exponent_policy = TC_RSA_EXPONENT_FIPS) noexcept
{
  return ::TC_RSA_validate_private_key(&key, exponent_policy, &workspace, &execution);
}
#endif

#if TC_RSA_VALIDATE_CRT_MASK
/** Check CRT components against an already validated, unchanged private key (RFC 8017 section
 * 3.2): dP = d mod (p - 1), dQ = d mod (q - 1) and qInv = q^-1 mod p. */
TC_CPP_NODISCARD inline rsa_result rsa_validate_crt(const rsa_private_key& key, const rsa_crt& crt,
                                                    const rsa_workspace& workspace,
                                                    TC_work_budget& work) noexcept
{
  return ::TC_RSA_validate_crt(&key, &crt, &workspace, &work);
}
#endif

#if TC_RSA_DERIVE_CRT_MASK
/** Derive fixed-width dP, dQ and qInv (RFC 8017 section 3.2) from an already validated
 * private key. Each output needs k/2 capacity, and exactly k/2 bytes are written to each. */
TC_CPP_NODISCARD inline rsa_result rsa_derive_crt(const rsa_private_key& key,
                                                  const rsa_crt_output& output,
                                                  const rsa_workspace& workspace,
                                                  TC_work_budget& work) noexcept
{
  return ::TC_RSA_derive_crt(&key, &output, &workspace, &work);
}
#endif

#if TC_RSA_SIGN_V15_MASK
/** Signing work for the key's public parameters, hash and allowed blinding attempts, or zero
 * if unavailable. */
TC_CPP_NODISCARD inline uint32_t rsa_sign_v15_work(const rsa_private_key& key,
                                                   const rsa_v15_options& options,
                                                   size_t attempts) noexcept
{
  return ::TC_RSA_sign_v15_work(&key, &options, attempts);
}

/** Sign a precomputed digest with RSASSA-PKCS1-v1_5 (RFC 8017 section 8.2.1) using a private
 * key validated with TC_RSA_validate_private_key and kept unchanged afterward. key.crt,
 * when set, holds values checked with TC_RSA_validate_crt. signature.capacity is at least k,
 * and exactly k bytes are written, only on TC_RSA_OK. */
TC_CPP_NODISCARD inline rsa_result rsa_sign_v15_digest(const rsa_private_key& key,
                                                       const rsa_v15_options& options, bytes digest,
                                                       const rsa_workspace& workspace,
                                                       buffer signature,
                                                       rsa_execution& execution) noexcept
{
  return ::TC_RSA_sign_v15_digest(&key, &options, digest, signature, &workspace, &execution);
}
#endif

#if TC_RSA_ENABLE_USE || TC_RSA_PSS_MASK
/** EMSA-PSS work for a modulus of modulus_bytes. The same cost covers the padding used in
 * encoding, signing and verification. */
TC_CPP_NODISCARD inline uint32_t rsa_encode_pss_work(const rsa_pss_options& options,
                                                     size_t modulus_bytes) noexcept
{
  return ::TC_RSA_encode_pss_work(&options, modulus_bytes);
}
#endif

#if TC_RSA_ENABLE_USE || TC_RSA_PSS_ENCODE_MASK
/** Encode a digest and caller-supplied salt with EMSA-PSS (RFC 8017 section 9.1.1).
 * encoded.capacity is the modulus size, 128, 256, 384 or 512 bytes, and emBits is one less
 * than that size in bits. */
TC_CPP_NODISCARD inline rsa_result rsa_encode_pss_digest(const rsa_pss_options& options,
                                                         bytes digest, bytes salt, buffer encoded,
                                                         TC_work_budget& work) noexcept
{
  return ::TC_RSA_encode_pss_digest(&options, digest, salt, encoded, &work);
}

/** Encode a digest for RSA-PSS using the chosen hash, mask generation settings and salt. */
template <size_t N>
TC_CPP_NODISCARD inline rsa_result
rsa_encode_pss_digest(const rsa_pss_options& options, bytes digest, bytes salt,
                      uint8_t (&encoded)[N], TC_work_budget& work) noexcept
{
  buffer output = {encoded, N};
  return rsa_encode_pss_digest(options, digest, salt, output, work);
}
#endif

#if TC_RSA_ENABLE_USE || TC_RSA_PSS_VERIFY_MASK
/** Verification work for the key and PSS options, or zero if unavailable. */
TC_CPP_NODISCARD inline uint32_t rsa_verify_pss_work(const rsa_public_key& key,
                                                     const rsa_pss_options& options) noexcept
{
  return ::TC_RSA_verify_pss_work(&key, &options);
}

/** RSASSA-PSS verification (RFC 8017 section 8.1.2) with explicit message and MGF hashes,
 * both enabled, and the expected salt length. */
TC_CPP_NODISCARD inline rsa_result rsa_verify_pss_digest(const rsa_public_key& key,
                                                         const rsa_pss_options& options,
                                                         bytes digest, bytes signature,
                                                         const rsa_workspace& workspace,
                                                         TC_work_budget& work) noexcept
{
  return ::TC_RSA_verify_pss_digest(&key, &options, digest, signature, &workspace, &work);
}
#endif

#if TC_RSA_ENABLE_USE || TC_RSA_PSS_VERIFY_PREPARED_MASK
/** Verification work for the key and PSS options, or zero if unavailable. */
TC_CPP_NODISCARD inline uint32_t
rsa_verify_pss_prepared_work(const rsa_prepared_public_key& setup,
                             const rsa_pss_options& options) noexcept
{
  return ::TC_RSA_verify_pss_prepared_work(&setup, &options);
}

/** PSS verification with a prepared setup, under the rules of TC_RSA_verify_v15_prepared.
 * Work: TC_RSA_verify_pss_prepared_work. */
TC_CPP_NODISCARD inline rsa_result rsa_verify_pss_prepared(const rsa_prepared_public_key& setup,
                                                           const rsa_pss_options& options,
                                                           bytes digest, bytes signature,
                                                           const rsa_workspace& workspace,
                                                           TC_work_budget& work) noexcept
{
  return ::TC_RSA_verify_pss_prepared(&setup, &options, digest, signature, &workspace, &work);
}
#endif

#if TC_RSA_ENABLE_USE || TC_RSA_OAEP_MASK
/** EME-OAEP encoding or decoding with both MGF1 masks: modulus_bytes + label length + 1, then
 * D + ceil(D/G)*(H + 5) and H + ceil(H/G)*(D + 5) for message-hash length H, MGF-hash length
 * G and D = modulus_bytes - H - 1. */
TC_CPP_NODISCARD inline uint32_t rsa_oaep_work(const rsa_oaep_options& options,
                                               size_t modulus_bytes) noexcept
{
  return ::TC_RSA_oaep_work(&options, modulus_bytes);
}
#endif

#if TC_RSA_ENABLE_USE || TC_RSA_PSS_SIGN_MASK
/** Signing work for the key's public parameters, PSS options and allowed blinding attempts,
 * or zero if unavailable. Includes the salt RNG request when the salt is nonempty. */
TC_CPP_NODISCARD inline uint32_t rsa_sign_pss_work(const rsa_private_key& key,
                                                   const rsa_pss_options& options,
                                                   size_t attempts) noexcept
{
  return ::TC_RSA_sign_pss_work(&key, &options, attempts);
}

/** RSASSA-PSS signing (RFC 8017 section 8.1.1) with explicit message and MGF hashes, both
 * enabled, and salt length. The RNG supplies the salt, then blinding bytes. */
TC_CPP_NODISCARD inline rsa_result rsa_sign_pss_digest(const rsa_private_key& key,
                                                       const rsa_pss_options& options, bytes digest,
                                                       const rsa_workspace& workspace,
                                                       buffer signature,
                                                       rsa_execution& execution) noexcept
{
  return ::TC_RSA_sign_pss_digest(&key, &options, digest, signature, &workspace, &execution);
}
#endif

#if TC_RSA_ENABLE_USE || TC_RSA_OAEP_ENCRYPT_MASK
/** Total work for OAEP encryption, or zero if the key or options are unsupported. */
TC_CPP_NODISCARD inline uint32_t rsa_encrypt_oaep_work(const rsa_public_key& key,
                                                       const rsa_oaep_options& options) noexcept
{
  return ::TC_RSA_encrypt_oaep_work(&key, &options);
}

/** RSAES-OAEP encryption (RFC 8017 section 7.1.1) with explicit message and MGF hashes, both
 * enabled. An empty label is {nullptr, 0}. ciphertext.capacity is at least k, and exactly k
 * bytes are written, only on TC_RSA_OK. */
TC_CPP_NODISCARD inline rsa_result rsa_encrypt_oaep(const rsa_public_key& key,
                                                    const rsa_oaep_options& options,
                                                    bytes plaintext, const rsa_workspace& workspace,
                                                    buffer ciphertext,
                                                    rsa_execution& execution) noexcept
{
  return ::TC_RSA_encrypt_oaep(&key, &options, plaintext, ciphertext, &workspace, &execution);
}
#endif

#if TC_RSA_ENABLE_USE || TC_RSA_OAEP_DECRYPT_MASK
/** Total work for OAEP decryption, or zero if the key or options are unsupported. */
TC_CPP_NODISCARD inline uint32_t rsa_decrypt_oaep_work(const rsa_private_key& key,
                                                       const rsa_oaep_options& options,
                                                       size_t attempts) noexcept
{
  return ::TC_RSA_decrypt_oaep_work(&key, &options, attempts);
}

/** RSAES-OAEP decryption (RFC 8017 section 7.1.2) with a validated, unchanged private key and
 * explicit hashes, both enabled. */
TC_CPP_NODISCARD inline rsa_result
rsa_decrypt_oaep(const rsa_private_key& key, const rsa_oaep_options& options, bytes ciphertext,
                 const rsa_workspace& workspace, buffer plaintext, size_t& plaintext_length,
                 rsa_execution& execution) noexcept
{
  return ::TC_RSA_decrypt_oaep(&key, &options, ciphertext, plaintext, &plaintext_length, &workspace,
                               &execution);
}
#endif
} // namespace tiny_crypto
#endif
#endif
