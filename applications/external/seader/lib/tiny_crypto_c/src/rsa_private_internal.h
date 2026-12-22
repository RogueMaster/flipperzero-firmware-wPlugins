/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_RSA_PRIVATE_INTERNAL_H_
#define TC_RSA_PRIVATE_INTERNAL_H_
#include <tiny_crypto/rsa.h>
#include "rsa_internal.h"
#include "mp_inverse_internal.h"
#include "rsa_prime_internal.h"

/* Sample 1 < blind < modulus with an inverse. Modulus, blind, inverse and
 * arena are separate. Arena has at least 6n limbs, the scratch size of
 * tc_mp_inverse. Its first n limbs hold the RNG draw and its next n limbs are
 * the range-check scratch until the inverse reuses the whole arena. */
TC_RSA_result tc_rsa_sample_blinding(const tc_mp_word* modulus, size_t n, tc_mp_word* blind,
                                     tc_mp_word* inverse, tc_mp_word* arena,
                                     const tc_rsa_random* rng, uint32_t* work);

/* Blinding steps over the Montgomery field mod n (RFC 8017 section 5.1.2,
 * note 1). Every operand is a Montgomery residue and one is R mod n.
 * blind_input sets out = c * blind^e. out is disjoint from blind, one and
 * temporary, and may equal c. */
void tc_rsa_blind_input(tc_mp_word* out, const tc_mp_word* c, const tc_mp_word* blind,
                        TC_bytes exponent, const tc_mp_word* one, const tc_mp_modulus* field,
                        tc_mp_word* temporary);

/* Unblind value with inverse, check value^e == c before publication, and
 * write value as length big-endian bytes. check and temporary are n-limb
 * scratch, disjoint from the other operands. A failed check leaves output
 * unchanged and reports TC_RSA_ERROR. */
TC_RSA_result tc_rsa_unblind_verify(tc_mp_word* value, const tc_mp_word* inverse,
                                    const tc_mp_word* c, TC_bytes exponent, const tc_mp_word* one,
                                    const tc_mp_modulus* field, tc_mp_word* check,
                                    tc_mp_word* temporary, uint8_t* output);

static inline int tc_rsa_private_exponent_check(const tc_mp_word* d, const tc_mp_word* modulus,
                                                size_t n, tc_mp_word* temporary)
{
  tc_mp_word nonzero = 0;
  for (size_t i = 0; i < n; ++i)
    nonzero |= d[i];
  const tc_mp_word below_modulus = tc_mp_subtract(temporary, d, modulus, n);
  return (nonzero != 0) & (d[0] & 1u) & below_modulus;
}

/* FIPS 186-5 A.1.1 1(b): e odd with 2^16 < e < 2^256. Leading zero octets
 * are ignored. */
static inline int tc_rsa_exponent_fips(const uint8_t* exponent, size_t length)
{
  while (length && !*exponent) {
    ++exponent;
    --length;
  }
  /* Three or more significant octets mean e >= 2^16, and an odd e is never
   * 2^16 itself. At most 32 octets mean e < 2^256. */
  return length >= 3 && length <= 32 && (exponent[length - 1] & 1u);
}

/* Check the two-prime component equations and the FIPS 186-5 A.1.1 key
 * criteria for n = p q with distinct odd p and q of width k = nlen/2.
 * Require sqrt(2) 2^(k-1) <= p, q and |p - q| > 2^(k-100). Also check
 * 2^k < d < LCM(p-1, q-1) and e d = 1 mod LCM(p-1, q-1). exponent_policy
 * selects the e range. Primality testing is separate. The key passed its
 * entry checks, and its magnitudes fit length bytes. All ranges and work are
 * disjoint. Scratch has 12n limbs and is wiped after use. Arithmetic on
 * secret values runs in time that depends only on the key size. Work counts
 * products and bit-serial reduction passes. */
TC_RSA_result tc_rsa_private_magnitudes_consistent(const tc_rsa_private_view* key,
                                                   TC_RSA_exponent_policy exponent_policy,
                                                   tc_mp_scratch area, uint32_t* work);

/* Full work for a length-byte modulus, matching TC_RSA_VALIDATE_WORK: the
 * component checks, then for each half-width factor one Miller-Rabin setup,
 * rounds rounds and attempts RNG requests. Returns 0 when the cost exceeds
 * a uint32_t budget. */
static inline int tc_rsa_validation_cost(size_t length, size_t rounds, size_t attempts,
                                         uint32_t* cost)
{
  const uint32_t component = UINT32_C(48) * (uint32_t)length + 2;
  const uint32_t setup = UINT32_C(24) * (uint32_t)(length / 2) + 3;
  const uint32_t round = UINT32_C(24) * (uint32_t)(length / 2) + 1;
  if (rounds > (UINT32_MAX - setup) / round)
    return 0;
  uint32_t factor = setup + (uint32_t)rounds * round;
  if (attempts > UINT32_MAX - factor)
    return 0;
  factor += (uint32_t)attempts;
  if (factor > (UINT32_MAX - component) / 2)
    return 0;
  *cost = component + 2 * factor;
  return 1;
}

/* Validate two-prime components and test each factor with rounds
 * Miller-Rabin rounds. The key passed its entry checks. max_attempts applies
 * per factor. Storage ownership matches the component check. Scratch needs
 * TC_RSA_VALIDATE_WORKSPACE_WORDS limbs. The caller's assurance policy
 * supplies rounds and an independent uniform RNG. The full cost from
 * tc_rsa_validation_cost is checked before any arithmetic, so a short
 * budget returns LIMIT with work, scratch and the RNG unchanged. */
TC_RSA_result tc_rsa_private_magnitudes_check(const tc_rsa_private_view* key,
                                              TC_RSA_exponent_policy exponent_policy, size_t rounds,
                                              const tc_rsa_random* rng, tc_mp_scratch area,
                                              uint32_t* work);

/* Full-width private operation for an already validated RSA key. The public
 * key passed tc_rsa_public_key_check, and d is nonempty and fits length
 * bytes. Input and output have length bytes. Input, output, scratch and work
 * ranges are disjoint. The caller checks ranges and random-source context
 * ownership. Scratch uses TC_RSA_RAW_PRIVATE_WORKSPACE_WORDS limbs and is
 * wiped after use. Work is tc_rsa_private_base_cost plus
 * tc_rsa_blinding_cost per RNG request. max_attempts bounds rejection
 * sampling. Output changes only after verification. */
TC_RSA_result tc_rsa_private_operation_magnitude(const TC_RSA_public_key* key, TC_bytes d,
                                                 const uint8_t* input, uint8_t* output,
                                                 const tc_rsa_random* rng, tc_mp_scratch area,
                                                 uint32_t* work);

/* d/p/q have passed private-key validation. Check dP=d mod(p-1),
 * dQ=d mod(q-1), and the least positive q^-1 mod p (RFC 8017 section 3.2).
 * key has CRT fields, and every magnitude fits the supported modulus length.
 * Inputs, work and scratch are disjoint. Scratch needs
 * TC_RSA_CRT_WORKSPACE_WORDS limbs and is wiped after use. */
TC_RSA_result tc_rsa_crt_consistent(const tc_rsa_private_view* key, tc_mp_scratch area,
                                    uint32_t* work);

/* Derive fixed-width CRT values from validated d, p and q magnitudes. The
 * view holds half-width p and q. Scratch needs TC_RSA_CRT_WORKSPACE_WORDS
 * limbs. Results stay in scratch until the caller publishes all three. */
TC_RSA_result tc_rsa_crt_derive(const tc_rsa_private_view* key, tc_mp_scratch area, uint32_t* work,
                                tc_mp_word** dp_out, tc_mp_word** dq_out, tc_mp_word** inverse_out);

/* Blinded two-prime CRT private operation (RFC 8017 section 5.1.2 step 2.b).
 * The key and CRT fields have already passed their public validation APIs,
 * remain unchanged, and hold half-width values in the view. Scratch uses
 * TC_RSA_RAW_PRIVATE_WORKSPACE_WORDS limbs, is disjoint from all inputs and
 * output, and is wiped on return. Work is tc_rsa_private_base_cost for the
 * CRT form plus tc_rsa_blinding_cost per RNG request. */
TC_RSA_result tc_rsa_crt_private_operation(const tc_rsa_private_view* key, const uint8_t* input,
                                           uint8_t* output, const tc_rsa_random* rng,
                                           tc_mp_scratch area, uint32_t* work);
/* Private operation for a validated key: the CRT form when the view has CRT
 * values, otherwise full-width exponentiation with d. Storage, cost and
 * output rules match the selected operation. */
TC_RSA_result tc_rsa_private_apply(const tc_rsa_private_view* key, const uint8_t* input,
                                   uint8_t* output, const tc_rsa_random* rng, tc_mp_scratch scratch,
                                   uint32_t* work);
#endif
