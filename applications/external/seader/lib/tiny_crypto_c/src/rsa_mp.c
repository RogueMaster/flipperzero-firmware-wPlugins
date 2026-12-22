/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The multi-precision routines at the RSA limb width. */
#include <tiny_crypto/rsa.h>
#if TC_ENABLE_RSA && (TC_RSA_GENERATE_MASK || TC_RSA_PUBLIC_EXP_MASK || TC_RSA_PRIVATE_EXP_MASK || \
                      TC_RSA_KEY_INSPECTION_MASK)
#define TC_MP_WORD_BITS TC_RSA_WORD_BITS
#if !TC_RSA_GENERATE_MASK && !TC_RSA_ENABLE_USE && !TC_RSA_VALIDATE_KEY_MASK
#define TC_MP_NO_PRIME_ARITHMETIC
#if !TC_RSA_CRT_MASK && !TC_RSA_CRT_PRIVATE_MASK
#define TC_MP_NO_DIVISION
#endif
#endif
#if !TC_RSA_PRIVATE_EXP_MASK && !TC_RSA_VALIDATE_KEY_MASK && !TC_RSA_GENERATE_MASK
#define TC_MP_NO_SECRET_EXPONENT
#endif
#if !TC_RSA_PRIVATE_EXP_MASK && !TC_RSA_DERIVE_CRT_MASK
#define TC_MP_NO_INVERSE
#endif
#if !TC_RSA_GENERATE_MASK && !TC_RSA_PUBLIC_EXP_MASK && !TC_RSA_PRIVATE_EXP_MASK &&                \
    !TC_RSA_VALIDATE_KEY_MASK
#define TC_MP_NO_MONTGOMERY
#endif
#include "mp_arith_internal.h"
#include "rsa_internal.h"

#if TC_RSA_GENERATE_MASK || TC_RSA_VALIDATE_KEY_MASK
int tc_rsa_factors_far_apart(const tc_mp_word* p, const tc_mp_word* q, size_t h,
                             tc_mp_word* scratch)
{
  const size_t threshold = h * TC_MP_WORD_BITS - 100;
  tc_mp_word* difference = scratch;
  tc_mp_word* other = difference + h;
  tc_mp_word* bound = other + h;
  const tc_mp_word below = tc_mp_subtract(difference, p, q, h);
  tc_mp_subtract(other, q, p, h);
  tc_mp_select(difference, other, difference, tc_mp_mask((unsigned)below), h);
  /* |p - q| > 2^threshold exactly when |p - q| - (2^threshold + 1) does not borrow. */
  memset(bound, 0, h * sizeof *bound);
  bound[threshold / TC_MP_WORD_BITS] =
      (tc_mp_word)((tc_mp_word)1u << (threshold % TC_MP_WORD_BITS));
  bound[0] |= 1u;
  return tc_mp_subtract(other, difference, bound, h) == 0;
}
#endif
#endif
