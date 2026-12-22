/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Definitions of the multi-precision routines that mp_internal.h,
 * mp_inverse_internal.h and mp_prime_internal.h declare. Include this once
 * per limb width: see TC_MP_ARITH in mp_internal.h. */
#ifndef TC_MP_ARITH_INTERNAL_H_
#define TC_MP_ARITH_INTERNAL_H_
#include "mp_internal.h"
#include "mp_inverse_internal.h"
#include "mp_prime_internal.h"

#ifndef TC_MP_NO_MONTGOMERY
/* R^2 mod p for R = 2^(n * TC_MP_WORD_BITS): 2 * n * TC_MP_WORD_BITS modular
 * doublings of 1. The count depends only on n, so a secret p leaks nothing
 * through it. */
TC_MP_ARITH void tc_mp_montgomery_r2(tc_mp_word* out, const tc_mp_word* p, size_t n,
                                     tc_mp_word* scratch)
{
  const size_t doublings = 2 * n * TC_MP_WORD_BITS;
  memset(out, 0, n * sizeof *out);
  out[0] = 1;
  for (size_t bit = 0; bit < doublings; ++bit)
    tc_mp_add_mod(out, out, out, p, n, scratch);
}

#endif

TC_MP_ARITH void tc_mp_multiply(tc_mp_word* out, const tc_mp_word* a, const tc_mp_word* b, size_t n)
{
  memset(out, 0, 2 * n * sizeof *out);
  for (size_t i = 0; i < n; ++i) {
    tc_mp_wide carry = 0;
    for (size_t j = 0; j < n; ++j) {
      tc_mp_wide value = (tc_mp_wide)a[i] * b[j] + out[i + j] + carry;
      out[i + j] = (tc_mp_word)value;
      carry = value >> TC_MP_WORD_BITS;
    }
    out[i + n] = (tc_mp_word)carry;
  }
}

#ifndef TC_MP_NO_DIVISION
TC_MP_ARITH void tc_mp_divide_words(tc_mp_word* quotient, tc_mp_word* remainder,
                                    const tc_mp_word* input, size_t input_words,
                                    const tc_mp_word* p, size_t n, tc_mp_word* scratch)
{
  memset(remainder, 0, n * sizeof *remainder);
  if (quotient)
    memset(quotient, 0, input_words * sizeof *quotient);
  for (size_t i = input_words; i; --i) {
    for (unsigned bit = TC_MP_WORD_BITS; bit; --bit) {
      tc_mp_wide carry = (input[i - 1] >> (bit - 1)) & 1u;
      for (size_t j = 0; j < n; ++j) {
        carry += (tc_mp_wide)remainder[j] * 2;
        remainder[j] = (tc_mp_word)carry;
        carry >>= TC_MP_WORD_BITS;
      }
      /* remainder < 2p here. Subtract p when the shifted value reaches it. */
      const tc_mp_word borrow = tc_mp_subtract(scratch, remainder, p, n);
      const tc_mp_word take = (tc_mp_word)((tc_mp_word)carry | (tc_mp_word)(borrow ^ 1u)) & 1u;
      tc_mp_select(remainder, scratch, remainder, tc_mp_mask((unsigned)take), n);
      if (quotient)
        quotient[i - 1] |= (tc_mp_word)(take << (bit - 1));
    }
  }
}

#endif

#ifndef TC_MP_NO_PRIME_ARITHMETIC
TC_MP_ARITH uint32_t tc_mp_divide_u32(tc_mp_word* quotient, const tc_mp_word* input, size_t n,
                                      uint32_t divisor)
{
  uint32_t remainder = 0;
  for (size_t i = n; i; --i) {
    const tc_mp_word word = input[i - 1];
    tc_mp_word q = 0;
    for (unsigned bit = TC_MP_WORD_BITS; bit; --bit) {
      const uint32_t take =
          tc_mp_mod_u32_step(&remainder, (unsigned)((word >> (bit - 1)) & 1u), divisor);
      q = (tc_mp_word)(q | ((tc_mp_word)take << (bit - 1)));
    }
    if (quotient)
      quotient[i - 1] = q;
  }
  return remainder;
}

TC_MP_ARITH uint32_t tc_mp_mod_u32_be(const uint8_t* value, size_t length, uint32_t divisor)
{
  uint32_t remainder = 0;
  for (size_t i = 0; i < length; ++i)
    for (unsigned bit = 8; bit; --bit)
      /* Only the remainder is needed. The quotient bit is discarded. */
      (void)tc_mp_mod_u32_step(&remainder, (unsigned)(value[i] >> (bit - 1)), divisor);
  return remainder;
}

#endif

#ifndef TC_MP_NO_MONTGOMERY
TC_MP_ARITH void tc_mp_montgomery_reduce(tc_mp_word* out, const tc_mp_modulus* m)
{
  const size_t n = m->n;
  tc_mp_word* t = m->product;
  t[2 * n] = 0;
  t[2 * n + 1] = 0;
  for (size_t i = 0; i < n; ++i) {
    tc_mp_word factor = (tc_mp_word)((tc_mp_wide)t[i] * m->n0);
    tc_mp_wide carry = 0;
    for (size_t j = 0; j < n; ++j) {
      tc_mp_wide value = (tc_mp_wide)factor * m->p[j] + t[i + j] + carry;
      t[i + j] = (tc_mp_word)value;
      carry = value >> TC_MP_WORD_BITS;
    }
    for (size_t j = i + n; j <= 2 * n; ++j) {
      carry += t[j];
      t[j] = (tc_mp_word)carry;
      carry >>= TC_MP_WORD_BITS;
    }
  }
  tc_mp_reduce(out, t + n, t[2 * n], m->p, n, m->reduced);
}

#if TC_MP_MONTGOMERY_MODE == TC_MP_MONTGOMERY_MODE_INTEGRATED
/* Coarsely integrated operand scanning: each limb of b adds a*b[i] to the
 * running total and then divides by the radix, so the total stays within
 * n + 2 limbs and is read and written once per limb of b. */
TC_MP_ARITH void tc_mp_montgomery(tc_mp_word* out, const tc_mp_word* a, const tc_mp_word* b,
                                  const tc_mp_modulus* m)
{
  const size_t n = m->n;
  tc_mp_word* t = m->product;
  memset(t, 0, (n + 2) * sizeof *t);
  for (size_t i = 0; i < n; ++i) {
    tc_mp_wide carry = 0;
    for (size_t j = 0; j < n; ++j) {
      const tc_mp_wide value = (tc_mp_wide)a[j] * b[i] + t[j] + carry;
      t[j] = (tc_mp_word)value;
      carry = value >> TC_MP_WORD_BITS;
    }
    carry += t[n];
    t[n] = (tc_mp_word)carry;
    t[n + 1] = (tc_mp_word)(carry >> TC_MP_WORD_BITS);
    const tc_mp_word factor = (tc_mp_word)((tc_mp_wide)t[0] * m->n0);
    carry = ((tc_mp_wide)factor * m->p[0] + t[0]) >> TC_MP_WORD_BITS;
    for (size_t j = 1; j < n; ++j) {
      const tc_mp_wide value = (tc_mp_wide)factor * m->p[j] + t[j] + carry;
      t[j - 1] = (tc_mp_word)value;
      carry = value >> TC_MP_WORD_BITS;
    }
    carry += t[n];
    t[n - 1] = (tc_mp_word)carry;
    t[n] = (tc_mp_word)(t[n + 1] + (carry >> TC_MP_WORD_BITS));
  }
  tc_mp_reduce(out, t, t[n], m->p, n, m->reduced);
}
#else
TC_MP_ARITH void tc_mp_montgomery(tc_mp_word* out, const tc_mp_word* a, const tc_mp_word* b,
                                  const tc_mp_modulus* m)
{
  tc_mp_multiply(m->product, a, b, m->n);
  tc_mp_montgomery_reduce(out, m);
}
#endif

#ifndef TC_MP_NO_SECRET_EXPONENT
TC_MP_ARITH void tc_mp_power_padded(tc_mp_word* out, const tc_mp_word* base, TC_bytes exponent,
                                    size_t width, const tc_mp_word* one, const tc_mp_modulus* m,
                                    tc_mp_word* temporary)
{
  memcpy(out, one, m->n * sizeof *out);
  const size_t padding = width - exponent.length;
  for (size_t i = 0; i < width; ++i) {
    const uint8_t value = i < padding ? 0 : exponent.data[i - padding];
    for (unsigned bit = 8; bit; --bit) {
      const tc_mp_word mask = tc_mp_mask((value >> (bit - 1)) & 1u);
      tc_mp_montgomery(out, out, out, m);
      tc_mp_montgomery(temporary, out, base, m);
      tc_mp_select(out, temporary, out, mask, m->n);
    }
  }
}

#if TC_RSA_POWER_MODE == TC_RSA_POWER_MODE_WINDOW
TC_MP_ARITH void tc_mp_power_window(tc_mp_word* out, const tc_mp_word* base, TC_bytes exponent,
                                    size_t width, const tc_mp_word* one, const tc_mp_modulus* m,
                                    tc_mp_word* table, tc_mp_word* temporary)
{
  const size_t n = m->n;
  const size_t padding = width - exponent.length;
  memcpy(table, one, n * sizeof *table);
  for (unsigned k = 1; k < 16; ++k)
    tc_mp_montgomery(table + k * n, table + (k - 1) * n, base, m);
  memcpy(out, one, n * sizeof *out);
  for (size_t i = 0; i < width; ++i) {
    const uint8_t value = i < padding ? 0 : exponent.data[i - padding];
    for (unsigned half = 0; half < 2; ++half) {
      const unsigned nibble = (value >> (4u - 4u * half)) & 0xfu;
      for (unsigned square = 0; square < 4; ++square)
        tc_mp_montgomery(out, out, out, m);
      memset(temporary, 0, n * sizeof *temporary);
      for (unsigned k = 0; k < 16; ++k) {
        /* (k ^ nibble) - 1 wraps to all ones exactly when k equals nibble. */
        const unsigned equal = (unsigned)(((k ^ nibble) - 1u) >> (sizeof(unsigned) * 8u - 1u)) & 1u;
        tc_mp_select(temporary, table + k * n, temporary, tc_mp_mask(equal), n);
      }
      tc_mp_montgomery(out, out, temporary, m);
    }
  }
}
#endif

#endif

TC_MP_ARITH void tc_mp_power_public(tc_mp_word* out, const tc_mp_word* base, TC_bytes exponent,
                                    const tc_mp_word* one, const tc_mp_modulus* m)
{
  int started = 0;
  memcpy(out, one, m->n * sizeof *out);
  for (size_t i = 0; i < exponent.length; ++i) {
    for (unsigned bit = 8; bit; --bit) {
      const unsigned set = (exponent.data[i] >> (bit - 1)) & 1u;
      if (started)
        tc_mp_montgomery(out, out, out, m);
      if (set) {
        if (started)
          tc_mp_montgomery(out, out, base, m);
        else {
          memcpy(out, base, m->n * sizeof *out);
          started = 1;
        }
      }
    }
  }
}

#endif

#ifndef TC_MP_NO_INVERSE
TC_MP_ARITH int tc_mp_inverse(tc_mp_word* out, const tc_mp_word* a, const tc_mp_word* p, size_t n,
                              tc_mp_word* scratch)
{
  tc_mp_word* u = scratch;
  tc_mp_word* v = u + n;
  tc_mp_word* r = v + n;
  tc_mp_word* s = r + n;
  tc_mp_word* difference = s + n;
  tc_mp_word* coefficient = difference + n;
  memcpy(u, a, n * sizeof *u);
  memcpy(v, p, n * sizeof *v);
  memset(r, 0, n * sizeof *r);
  r[0] = 1;
  memset(s, 0, n * sizeof *s);
  for (size_t step = 0; step < 2 * n * TC_MP_WORD_BITS; ++step) {
    const tc_mp_word borrow = tc_mp_subtract(difference, u, v, n);
    const unsigned u_odd = u[0] & 1u, v_odd = v[0] & 1u;
    const tc_mp_word swap = tc_mp_mask(u_odd & ((v_odd ^ 1u) | (unsigned)borrow));
    /* Put an even operand first. For two odd operands, put the larger first. */
    tc_mp_swap(u, v, swap, n);
    tc_mp_swap(r, s, swap, n);
    const tc_mp_word odd = tc_mp_mask((unsigned)(u[0] & 1u));
    /* Two odd operands swap exactly when u - v borrowed, so negating the
     * difference yields the larger minus the smaller. */
    tc_mp_negate(difference, swap, n);
    tc_mp_sub_mod(coefficient, r, s, p, n);
    tc_mp_select(u, difference, u, odd, n);
    tc_mp_select(r, coefficient, r, odd, n);
    tc_mp_shift_right(u, n, 0);
    tc_mp_half_mod(r, p, n);
  }
  tc_mp_word u_difference = u[0] ^ 1u, v_difference = v[0] ^ 1u;
  for (size_t i = 1; i < n; ++i) {
    u_difference |= u[i];
    v_difference |= v[i];
  }
  if (u_difference && v_difference)
    return 0;
  tc_mp_select(out, r, s, tc_mp_mask((unsigned)(u_difference == 0)), n);
  return 1;
}

#endif

#ifndef TC_MP_NO_PRIME_ARITHMETIC
TC_MP_ARITH void tc_mp_gcd(tc_mp_word* out, const tc_mp_word* a, const tc_mp_word* b, size_t n,
                           tc_mp_word* scratch)
{
  const size_t bits = n * TC_MP_WORD_BITS;
  tc_mp_word* x = scratch;
  tc_mp_word* y = x + n;
  tc_mp_word* difference = y + n;
  memcpy(x, a, n * sizeof *x);
  memcpy(y, b, n * sizeof *y);
  /* Remove the common factor 2^k, counting k without branching. */
  size_t shift = 0;
  for (size_t i = 0; i < bits; ++i) {
    const tc_mp_word both_even = (tc_mp_word)(((x[0] | y[0]) & 1u) ^ 1u);
    const tc_mp_word mask = tc_mp_mask((unsigned)both_even);
    memcpy(difference, x, n * sizeof *x);
    tc_mp_shift_right(difference, n, 0);
    tc_mp_select(x, difference, x, mask, n);
    memcpy(difference, y, n * sizeof *y);
    tc_mp_shift_right(difference, n, 0);
    tc_mp_select(y, difference, y, mask, n);
    shift += both_even;
  }
  /* Keep x odd: at least one operand is odd now. */
  tc_mp_swap(x, y, tc_mp_mask((unsigned)((x[0] & 1u) ^ 1u)), n);
  /* Each step clears one bit of x + y, so 2 * bits steps reach y = 0. */
  for (size_t i = 0; i < 2 * bits; ++i) {
    const tc_mp_word odd = (tc_mp_word)(y[0] & 1u);
    const tc_mp_word below = tc_mp_subtract(difference, y, x, n);
    /* For odd y below x, swap so that y - x is nonnegative. */
    tc_mp_swap(x, y, tc_mp_mask((unsigned)(odd & below)), n);
    tc_mp_subtract(difference, y, x, n);
    tc_mp_select(y, difference, y, tc_mp_mask((unsigned)odd), n);
    tc_mp_shift_right(y, n, 0);
  }
  /* Restore 2^k. shift <= bits, and every step is performed. */
  for (size_t i = 0; i < bits; ++i) {
    const tc_mp_word apply = tc_mp_mask((unsigned)(i < shift));
    tc_mp_wide carry = 0;
    for (size_t j = 0; j < n; ++j) {
      carry += (tc_mp_wide)x[j] * 2;
      difference[j] = (tc_mp_word)carry;
      carry >>= TC_MP_WORD_BITS;
    }
    tc_mp_select(x, difference, x, apply, n);
  }
  memcpy(out, x, n * sizeof *out);
}

TC_MP_ARITH size_t tc_mp_miller_rabin_prepare(const tc_mp_word* p, size_t n, tc_mp_word* scratch)
{
  const size_t length = n * sizeof(tc_mp_word), bits = n * TC_MP_WORD_BITS;
  tc_mp_word* odd = scratch;
  uint8_t* exponent = (uint8_t*)(odd + n);
  tc_mp_word* one = odd + 2 * n;
  tc_mp_word* minus_one = one + n;
  tc_mp_word* value = minus_one + n;
  tc_mp_word* encoded_base = value + n;
  tc_mp_word* temporary = encoded_base + n;
  tc_mp_word* reduced = temporary + n;
  tc_mp_word* product = reduced + n;
  memcpy(odd, p, length);
  --odd[0];
  size_t twos = 0;
  unsigned counting = 1;
  for (size_t i = 0; i < n; ++i) {
    for (unsigned bit = 0; bit < TC_MP_WORD_BITS; ++bit) {
      counting &= ((odd[i] >> bit) & 1u) ^ 1u;
      twos += counting;
    }
  }
  /* Fixed passes keep the shift schedule independent of trailing zero bits. */
  for (size_t step = 0; step < bits; ++step) {
    memcpy(temporary, odd, length);
    tc_mp_shift_right(temporary, n, 0);
    tc_mp_select(odd, temporary, odd, tc_mp_mask((unsigned)(step < twos)), n);
  }
  tc_mp_to_be(exponent, odd, length);
  const tc_mp_word factor = tc_mp_montgomery_factor(p[0]);
  /* The odd-part buffer can now hold R^2. */
  tc_mp_montgomery_r2(odd, p, n, reduced);
  memset(one, 0, length);
  one[0] = 1;
  const tc_mp_modulus field = {p, n, factor, product, reduced};
  tc_mp_montgomery(one, one, odd, &field);
  tc_mp_subtract(minus_one, p, one, n);
  return twos;
}

TC_MP_ARITH int tc_mp_miller_rabin_round(const tc_mp_word* p, const tc_mp_word* base, size_t n,
                                         size_t twos, tc_mp_word* scratch)
{
  const size_t length = n * sizeof(tc_mp_word), bits = n * TC_MP_WORD_BITS;
  const tc_mp_word* r2 = scratch;
  const uint8_t* exponent = (const uint8_t*)(scratch + n);
  const tc_mp_word* one = scratch + 2 * n;
  const tc_mp_word* minus_one = one + n;
  tc_mp_word* value = scratch + 4 * n;
  tc_mp_word* encoded_base = value + n;
  tc_mp_word* temporary = encoded_base + n;
  tc_mp_word* reduced = temporary + n;
  tc_mp_word* product = reduced + n;
  const tc_mp_modulus field = {p, n, tc_mp_montgomery_factor(p[0]), product, reduced};
  tc_mp_montgomery(encoded_base, base, r2, &field);
  tc_mp_power(value, encoded_base, (TC_bytes){exponent, length}, one, &field, temporary);
  unsigned passed = (unsigned)(tc_mp_equal(value, one, n) | tc_mp_equal(value, minus_one, n));
  /* Only the first twos-1 squares contribute to the round's result. */
  for (size_t step = 1; step < bits; ++step) {
    tc_mp_montgomery(value, value, value, &field);
    passed |= (unsigned)(step < twos) & (unsigned)tc_mp_equal(value, minus_one, n);
  }
  return (int)passed;
}
#endif
#endif
