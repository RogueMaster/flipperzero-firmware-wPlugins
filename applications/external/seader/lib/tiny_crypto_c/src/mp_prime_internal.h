/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_MP_PRIME_INTERNAL_H_
#define TC_MP_PRIME_INTERNAL_H_
#include "mp_internal.h"

/* Candidate setup for FIPS 186-5 B.3.1. Odd p > 3. n > 0 and n*word_bits
 * fits size_t. Scratch has 10n+2 limbs, disjoint from p. Its first four rows
 * retain R^2, the odd exponent, Montgomery one and minus one across rounds.
 * Return the trailing-zero count of p-1. Caller bounds work and wipes scratch. */
TC_MP_ARITH size_t tc_mp_miller_rabin_prepare(const tc_mp_word* p, size_t n, tc_mp_word* scratch);

/* Base satisfies 1 < base < p-1. Reuse the unchanged candidate and prepared
 * scratch. Rows four onward are temporary. Return 1 for a passing round. */
TC_MP_ARITH int tc_mp_miller_rabin_round(const tc_mp_word* p, const tc_mp_word* base, size_t n,
                                         size_t twos, tc_mp_word* scratch);

#endif
