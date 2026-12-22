/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* HKDF extract, expand and one-shot derive over each enabled HMAC-SHA family.
 * Standards: RFC 5869, SP 800-56C Rev. 2 section 5.
 * Configuration: TC_ENABLE_HKDF, TC_ENABLE_HMAC and TC_HKDF_SHA* operation switches.
 * Work: every function charges no work budget. The functions return TC_OK
 * or TC_ERROR.
 * Contracts: docs/api.md. Guide: docs/hkdf.md. */
#ifndef TINY_CRYPTO_HKDF_H_
#define TINY_CRYPTO_HKDF_H_

#include <tiny_crypto/common.h>

#if TC_ENABLE_HKDF
#include <tiny_crypto/hash.h>

#ifdef __cplusplus
extern "C" {
#endif

/* RFC 5869 HKDF over each enabled HMAC-SHA family.
 *
 * extract (RFC 5869 section 2.2) computes PRK = HMAC(salt, IKM) and writes
 * exactly TC_SHA*_DIGESTLEN bytes to prk. The input keying material is the
 * concatenation of ikm_count spans, read in order without copying. ikm may
 * be NULL when ikm_count is 0. Pass one span for an ordinary secret, or Z
 * and T for an SP 800-56C Rev. 2 hybrid secret Z || T. An empty salt is the
 * RFC's all-zero salt.
 *
 * expand (section 2.3) accepts a PRK at least one digest long and writes
 * exactly output.capacity bytes, 1..255 * HashLen. derive runs extract then
 * expand and wipes its PRK. Every HMAC context and chaining block lives on
 * the stack and is wiped before return.
 *
 * A span may have NULL data only when it is empty. Output must be disjoint
 * from every input, including the ikm array. Each function returns TC_OK, or
 * TC_ERROR with output unchanged for a NULL output, an invalid span, a NULL
 * ikm with a nonzero ikm_count, an ikm_count whose array size overflows
 * size_t, an overlap, a short or NULL PRK (expand) or an output.capacity
 * outside 1..255 * HashLen. A failure after processing begins wipes
 * output. */
#define TC_HKDF_DECLARE_EXTRACT(N)                                                                 \
  TC_status TC_HKDF_SHA##N##_extract(TC_bytes salt, const TC_bytes* ikm, size_t ikm_count,         \
                                     uint8_t prk[TC_SHA##N##_DIGESTLEN])

#define TC_HKDF_DECLARE_EXPAND(N)                                                                  \
  TC_status TC_HKDF_SHA##N##_expand(TC_bytes prk, TC_bytes info, TC_buffer output)

#define TC_HKDF_DECLARE_DERIVE(N)                                                                  \
  TC_status TC_HKDF_SHA##N##_derive(TC_bytes salt, const TC_bytes* ikm, size_t ikm_count,          \
                                    TC_bytes info, TC_buffer output)

#if TC_HKDF_CAN_EXTRACT(SHA1)
/** Extract one SHA1 digest of pseudorandom key material from the ordered input spans. An
 * empty salt selects the RFC 5869 zero salt. */
TC_HKDF_DECLARE_EXTRACT(1);
#endif
#if TC_HKDF_CAN_EXPAND(SHA1)
/** Expand a pseudorandom key of at least one SHA1 digest with info. Request up to 255 digest
 * blocks in the output buffer. */
TC_HKDF_DECLARE_EXPAND(1);
#endif
#if TC_HKDF_CAN_DERIVE(SHA1)
/** Run HKDF with SHA1 over the ordered input spans. The output capacity selects the derived
 * length. Keep output disjoint from inputs. */
TC_HKDF_DECLARE_DERIVE(1);
#endif
#if TC_HKDF_CAN_EXTRACT(SHA224)
/** Extract one SHA224 digest of pseudorandom key material from the ordered input spans. An
 * empty salt selects the RFC 5869 zero salt. */
TC_HKDF_DECLARE_EXTRACT(224);
#endif
#if TC_HKDF_CAN_EXPAND(SHA224)
/** Expand a pseudorandom key of at least one SHA224 digest with info. Request up to 255
 * digest blocks in the output buffer. */
TC_HKDF_DECLARE_EXPAND(224);
#endif
#if TC_HKDF_CAN_DERIVE(SHA224)
/** Run HKDF with SHA224 over the ordered input spans. The output capacity selects the derived
 * length. Keep output disjoint from inputs. */
TC_HKDF_DECLARE_DERIVE(224);
#endif
#if TC_HKDF_CAN_EXTRACT(SHA256)
/** Extract one SHA256 digest of pseudorandom key material from the ordered input spans. An
 * empty salt selects the RFC 5869 zero salt. */
TC_HKDF_DECLARE_EXTRACT(256);
#endif
#if TC_HKDF_CAN_EXPAND(SHA256)
/** Expand a pseudorandom key of at least one SHA256 digest with info. Request up to 255
 * digest blocks in the output buffer. */
TC_HKDF_DECLARE_EXPAND(256);
#endif
#if TC_HKDF_CAN_DERIVE(SHA256)
/** Run HKDF with SHA256 over the ordered input spans. The output capacity selects the derived
 * length. Keep output disjoint from inputs. */
TC_HKDF_DECLARE_DERIVE(256);
#endif
#if TC_HKDF_CAN_EXTRACT(SHA384)
/** Extract one SHA384 digest of pseudorandom key material from the ordered input spans. An
 * empty salt selects the RFC 5869 zero salt. */
TC_HKDF_DECLARE_EXTRACT(384);
#endif
#if TC_HKDF_CAN_EXPAND(SHA384)
/** Expand a pseudorandom key of at least one SHA384 digest with info. Request up to 255
 * digest blocks in the output buffer. */
TC_HKDF_DECLARE_EXPAND(384);
#endif
#if TC_HKDF_CAN_DERIVE(SHA384)
/** Run HKDF with SHA384 over the ordered input spans. The output capacity selects the derived
 * length. Keep output disjoint from inputs. */
TC_HKDF_DECLARE_DERIVE(384);
#endif
#if TC_HKDF_CAN_EXTRACT(SHA512)
/** Extract one SHA512 digest of pseudorandom key material from the ordered input spans. An
 * empty salt selects the RFC 5869 zero salt. */
TC_HKDF_DECLARE_EXTRACT(512);
#endif
#if TC_HKDF_CAN_EXPAND(SHA512)
/** Expand a pseudorandom key of at least one SHA512 digest with info. Request up to 255
 * digest blocks in the output buffer. */
TC_HKDF_DECLARE_EXPAND(512);
#endif
#if TC_HKDF_CAN_DERIVE(SHA512)
/** Run HKDF with SHA512 over the ordered input spans. The output capacity selects the derived
 * length. Keep output disjoint from inputs. */
TC_HKDF_DECLARE_DERIVE(512);
#endif

#undef TC_HKDF_DECLARE_EXTRACT
#undef TC_HKDF_DECLARE_EXPAND
#undef TC_HKDF_DECLARE_DERIVE

#ifdef __cplusplus
}
#endif
#endif /* TC_ENABLE_HKDF */
#endif /* TINY_CRYPTO_HKDF_H_ */
