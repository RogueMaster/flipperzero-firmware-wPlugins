/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_MP_INVERSE_INTERNAL_H_
#define TC_MP_INVERSE_INTERNAL_H_
#include "mp_internal.h"

/* a,b < p. out may equal a or b. */
static inline void tc_mp_sub_mod(tc_mp_word* out, const tc_mp_word* a, const tc_mp_word* b,
                                 const tc_mp_word* p, size_t n)
{
  const tc_mp_word borrow = tc_mp_subtract(out, a, b, n);
  const tc_mp_word mask = tc_mp_barrier(tc_mp_mask((unsigned)borrow));
  tc_mp_wide carry = 0;
  for (size_t i = 0; i < n; ++i) {
    carry += (tc_mp_wide)out[i] + (p[i] & mask);
    out[i] = (tc_mp_word)carry;
    carry >>= TC_MP_WORD_BITS;
  }
}

/* For odd p and a < p, (a + (a mod 2)*p)/2 is division by two modulo p. */
static inline void tc_mp_half_mod(tc_mp_word* a, const tc_mp_word* p, size_t n)
{
  const tc_mp_word mask = tc_mp_barrier(tc_mp_mask((unsigned)(a[0] & 1u)));
  tc_mp_wide carry = 0;
  for (size_t i = 0; i < n; ++i) {
    carry += (tc_mp_wide)a[i] + (p[i] & mask);
    a[i] = (tc_mp_word)carry;
    carry >>= TC_MP_WORD_BITS;
  }
  tc_mp_shift_right(a, n, (tc_mp_word)carry);
}

/* Replace value by its two's complement when mask is all ones. */
static inline void tc_mp_negate(tc_mp_word* value, tc_mp_word mask, size_t n)
{
  mask = tc_mp_barrier(mask);
  tc_mp_wide carry = mask & 1u;
  for (size_t i = 0; i < n; ++i) {
    carry += (tc_mp_word)(value[i] ^ mask);
    value[i] = (tc_mp_word)carry;
    carry >>= TC_MP_WORD_BITS;
  }
}

static inline void tc_mp_swap(tc_mp_word* a, tc_mp_word* b, tc_mp_word mask, size_t n)
{
  mask = tc_mp_barrier(mask);
  for (size_t i = 0; i < n; ++i) {
    const tc_mp_word difference = (a[i] ^ b[i]) & mask;
    a[i] ^= difference;
    b[i] ^= difference;
  }
}

/* Binary extended GCD for odd p > 1 and a < p. n > 0, and 2*n*word_bits fits
 * size_t. Every iteration halves one nonzero GCD operand until one reaches zero.
 * Their combined bit lengths bound the iteration count. r*a=u and s*a=v mod p.
 * Inputs, out and scratch (6n limbs) are disjoint. Failure preserves out.
 * The caller wipes scratch, which contains input-dependent coefficients. */
TC_MP_ARITH int tc_mp_inverse(tc_mp_word* out, const tc_mp_word* a, const tc_mp_word* p, size_t n,
                              tc_mp_word* scratch);
/* Greatest common divisor of nonzero a and b with a fixed iteration count
 * (binary GCD after Stein). out has n limbs. scratch has 3n limbs and is
 * disjoint from the inputs and out. The caller wipes it. Loop bounds and
 * memory access depend only on n. */
TC_MP_ARITH void tc_mp_gcd(tc_mp_word* out, const tc_mp_word* a, const tc_mp_word* b, size_t n,
                           tc_mp_word* scratch);
#endif
