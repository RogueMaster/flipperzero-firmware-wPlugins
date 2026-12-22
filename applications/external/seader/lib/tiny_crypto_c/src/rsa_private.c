/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * RSA private-key operations: raw private, CRT validation and derivation,
 * key validation and PKCS #1 v1.5 and PSS signing.
 *
 * Every public entry checks its arguments once, in this order: NULL and
 * overlapping storage (ARGUMENT), the digest length of a known hash
 * (ARGUMENT), the key and CRT values (UNSUPPORTED or INVALID), the scheme
 * parameters (UNSUPPORTED or INVALID), received input lengths (INVALID), then
 * output capacity, workspace, RNG attempts and work (LIMIT). Kernels receive
 * the checked tc_rsa_private_view and repeat none of these checks. */
#include <tiny_crypto/rsa.h>
#if TC_RSA_PRIVATE_EXP_MASK || TC_RSA_KEY_INSPECTION_MASK
#define TC_MP_WORD_BITS TC_RSA_WORD_BITS
#if TC_RSA_ENABLE_USE || TC_RSA_PSS_SIGN_MASK
#include "rsa_padding_internal.h"
#endif
#include "rsa_private_internal.h"
#include "rsa_internal.h"

#if TC_RSA_PRIVATE_EXP_MASK
/* Secret exponentiation in the mode the build selects. table is the window
 * table region of the workspace. The binary ladder leaves it unused. */
static void tc_rsa_power(tc_mp_word* out, const tc_mp_word* base, TC_bytes exponent, size_t width,
                         const tc_mp_word* one, const tc_mp_modulus* m, tc_mp_word* table,
                         tc_mp_word* temporary)
{
#if TC_RSA_POWER_MODE == TC_RSA_POWER_MODE_WINDOW
  tc_mp_power_window(out, base, exponent, width, one, m, table, temporary);
#else
  (void)table;
  tc_mp_power_padded(out, base, exponent, width, one, m, temporary);
#endif
}

TC_RSA_result tc_rsa_sample_blinding(const tc_mp_word* modulus, size_t n, tc_mp_word* blind,
                                     tc_mp_word* inverse, tc_mp_word* arena,
                                     const tc_rsa_random* rng, uint32_t* work)
{
  const TC_random_fn random = rng->source.fill;
  void* const random_context = rng->source.context;
  const size_t max_attempts = rng->attempts;
  const size_t length = n * sizeof(tc_mp_word);
  const uint32_t attempt_work = tc_rsa_blinding_cost(length);
  tc_mp_word* reduced = arena + n;
  for (size_t attempt = 0; attempt < max_attempts; ++attempt) {
    if (*work < attempt_work)
      return TC_RSA_LIMIT;
    *work -= attempt_work;
    if (random(random_context, (uint8_t*)arena, length) != TC_OK)
      return TC_RSA_ERROR;
    tc_mp_from_be(blind, (const uint8_t*)arena, length);
    const tc_mp_word below_modulus = tc_mp_subtract(reduced, blind, modulus, n);
    tc_mp_word above_one = (tc_mp_word)(blind[0] & ~(tc_mp_word)1u);
    for (size_t i = 1; i < n; ++i)
      above_one |= blind[i];
    if (below_modulus && above_one && tc_mp_inverse(inverse, blind, modulus, n, arena))
      return TC_RSA_OK;
  }
  return TC_RSA_LIMIT;
}

void tc_rsa_blind_input(tc_mp_word* out, const tc_mp_word* c, const tc_mp_word* blind,
                        TC_bytes exponent, const tc_mp_word* one, const tc_mp_modulus* field,
                        tc_mp_word* temporary)
{
  (void)temporary;
  tc_mp_power_public(out, blind, exponent, one, field);
  tc_mp_montgomery(out, c, out, field);
}

TC_RSA_result tc_rsa_unblind_verify(tc_mp_word* value, const tc_mp_word* inverse,
                                    const tc_mp_word* c, TC_bytes exponent, const tc_mp_word* one,
                                    const tc_mp_modulus* field, tc_mp_word* check,
                                    tc_mp_word* temporary, uint8_t* output)
{
  const size_t n = field->n;
  (void)temporary;
  tc_mp_montgomery(value, value, inverse, field);
  tc_mp_power_public(check, value, exponent, one, field);
  tc_mp_word difference = 0;
  for (size_t i = 0; i < n; ++i)
    difference |= check[i] ^ c[i];
  TC_TEST_DECLASSIFY(difference);
  if (difference)
    return TC_RSA_ERROR;
  memset(check, 0, n * sizeof *check);
  check[0] = 1;
  tc_mp_montgomery(value, value, check, field);
  tc_mp_to_be(output, value, n * sizeof *value);
  return TC_RSA_OK;
}

#endif

#if TC_RSA_VALIDATE_KEY_MASK
TC_RSA_result tc_rsa_private_magnitudes_consistent(const tc_rsa_private_view* key,
                                                   TC_RSA_exponent_policy exponent_policy,
                                                   tc_mp_scratch area, uint32_t* work)
{
  const uint8_t* const modulus = key->public_key->modulus.data;
  const size_t length = key->public_key->modulus.length;
  const uint8_t* const exponent = key->public_key->exponent.data;
  const size_t exponent_length = key->public_key->exponent.length;
  const TC_bytes d_bytes = key->d, p_bytes = key->p, q_bytes = key->q;
  tc_mp_word* const scratch = area.words;
  const size_t scratch_words = area.capacity;
  TC_RSA_result status;
  if (exponent_policy == TC_RSA_EXPONENT_FIPS && !tc_rsa_exponent_fips(exponent, exponent_length))
    return TC_RSA_INVALID;
  const size_t n = length / sizeof(tc_mp_word), h = n / 2, required = 12 * n;
  const size_t cost = 48 * length + 2;
  if (scratch_words < required || *work < cost)
    return TC_RSA_LIMIT;
  *work -= (uint32_t)cost; /* cost <= *work, checked above. */
  tc_mp_word* p = scratch;
  tc_mp_word* q = p + n;
  tc_mp_word* d = q + n;
  tc_mp_word* e = d + n;
  tc_mp_word* product = e + n; /* 2n limbs */
  tc_mp_word* remainder = product + 2 * n;
  tc_mp_word* temporary = remainder + n;
  tc_mp_word* lambda = temporary + n;
  tc_mp_word* gcd = lambda + n;
  tc_mp_word* extra = gcd + n; /* 2n limbs */
  tc_mp_from_be_padded(p, p_bytes.data, p_bytes.length, length);
  tc_mp_from_be_padded(q, q_bytes.data, q_bytes.length, length);
  tc_mp_from_be_padded(d, d_bytes.data, d_bytes.length, length);
  tc_mp_from_be(remainder, modulus, length);
  status = TC_RSA_INVALID;
  if (!tc_rsa_private_exponent_check(d, remainder, n, temporary))
    goto cleanup;
  tc_mp_word p_above_one = (tc_mp_word)(p[0] & ~(tc_mp_word)1u);
  tc_mp_word q_above_one = (tc_mp_word)(q[0] & ~(tc_mp_word)1u);
  tc_mp_word distinct = p[0] ^ q[0];
  for (size_t i = 1; i < n; ++i) {
    p_above_one |= p[i];
    q_above_one |= q[i];
    distinct |= p[i] ^ q[i];
  }
  if (!(p[0] & q[0] & 1u) || !p_above_one || !q_above_one || !distinct)
    goto cleanup;
  tc_mp_multiply(product, p, q, n);
  tc_mp_word difference = 0;
  for (size_t i = 0; i < n; ++i)
    difference |= (product[i] ^ remainder[i]) | product[n + i];
  if (difference)
    goto cleanup;
  /* The factors fit h limbs. Accumulate the remaining criteria as masks. */
  tc_mp_word failed = 0;
  const tc_mp_word* factors[] = {p, q};
  for (size_t i = 0; i < 2; ++i) {
    /* FIPS 186-5 A.1.3: each prime has exactly half the modulus bit length,
     * so its upper h limbs are zero and the top bit of limb h - 1 is set. */
    failed |= (tc_mp_word)~tc_mp_zero_mask(factors[i] + h, n - h);
    failed |= (tc_mp_word)(((factors[i][h - 1] >> (TC_MP_WORD_BITS - 1)) & 1u) ^ 1u);
    /* p >= sqrt(2) 2^(k-1) exactly when p^2 >= 2^(2k-1), the top bit of 2k bits. */
    tc_mp_multiply(product, factors[i], factors[i], h);
    failed |= (tc_mp_word)(((product[n - 1] >> (TC_MP_WORD_BITS - 1)) & 1u) ^ 1u);
  }
  failed |= (tc_mp_word)!tc_rsa_factors_far_apart(p, q, h, extra);
  /* Both factors are odd, so the decrements need no borrow. */
  --p[0];
  --q[0];
  tc_mp_multiply(product, p, q, h); /* phi, n limbs */
  memset(gcd, 0, n * sizeof *gcd);
  tc_mp_gcd(gcd, p, q, h, extra);
  tc_mp_divide_words(lambda, remainder, product, n, gcd, n, temporary);
  /* 2^k < d: d - (2^k + 1) does not borrow. d < lambda: d - lambda borrows. */
  memset(gcd, 0, n * sizeof *gcd);
  gcd[0] = 1;
  gcd[h] = 1;
  failed |= tc_mp_subtract(temporary, d, gcd, n);
  failed |= (tc_mp_word)(tc_mp_subtract(temporary, d, lambda, n) ^ 1u);
  /* e d = 1 mod lambda. */
  tc_mp_from_be_padded(e, exponent, exponent_length, length);
  tc_mp_multiply(product, d, e, n);
  tc_mp_divide_words(NULL, remainder, product, 2 * n, lambda, n, temporary);
  remainder[0] ^= 1u;
  failed |= (tc_mp_word)~tc_mp_zero_mask(remainder, n);
  if (!failed)
    status = TC_RSA_OK;
cleanup:
  TC_secure_zero(scratch, required * sizeof *scratch);
  return status;
}

TC_RSA_result tc_rsa_private_magnitudes_check(const tc_rsa_private_view* key,
                                              TC_RSA_exponent_policy exponent_policy, size_t rounds,
                                              const tc_rsa_random* rng, tc_mp_scratch area,
                                              uint32_t* work)
{
  const size_t length = key->public_key->modulus.length;
  const size_t max_attempts = rng->attempts;
  tc_mp_word* const scratch = area.words;
  const size_t scratch_words = area.capacity;
  const size_t required = TC_RSA_VALIDATE_WORKSPACE_WORDS(length * 8);
  uint32_t full_cost;
  if (scratch_words < required || max_attempts < rounds ||
      !tc_rsa_validation_cost(length, rounds, max_attempts, &full_cost) || *work < full_cost)
    return TC_RSA_LIMIT;
  TC_RSA_result status = tc_rsa_private_magnitudes_consistent(key, exponent_policy, area, work);
  /* The entry checks stripped each factor to half the modulus width, so
   * Miller-Rabin runs at that width. */
  const TC_bytes factors[] = {key->p, key->q};
  for (size_t i = 0; status == TC_RSA_OK && i < 2; ++i)
    status = tc_rsa_probable_prime_magnitude(factors[i], length / 2, rounds, rng, area, work);
  TC_secure_zero(scratch, required * sizeof *scratch);
  return status;
}

#endif

#if TC_RSA_FULL_PRIVATE_MASK
TC_RSA_result tc_rsa_private_operation_magnitude(const TC_RSA_public_key* key, TC_bytes d,
                                                 const uint8_t* input, uint8_t* output,
                                                 const tc_rsa_random* rng, tc_mp_scratch area,
                                                 uint32_t* work)
{
  const uint8_t* const modulus = key->modulus.data;
  const size_t length = key->modulus.length;
  const uint8_t* const exponent = key->exponent.data;
  const size_t exponent_length = key->exponent.length;
  const size_t max_attempts = rng->attempts;
  tc_mp_word* const scratch = area.words;
  const size_t scratch_words = area.capacity;
  TC_RSA_result status;
  const size_t n = length / sizeof(tc_mp_word);
  const size_t required = TC_RSA_RAW_PRIVATE_WORKSPACE_WORDS(length * 8);
  const uint32_t operations = tc_rsa_private_base_cost(length, exponent_length, 0);
  if (!max_attempts || scratch_words < required || *work < operations)
    return TC_RSA_LIMIT;
  *work -= operations;
  tc_mp_word* p = scratch;
  tc_mp_word* c = p + n;
  tc_mp_word* blind = c + n;
  tc_mp_word* inverse = blind + n;
  tc_mp_word* r2 = inverse + n;
  tc_mp_word* one = r2 + n;
  tc_mp_word* result = one + n;
  tc_mp_word* arena = result + n;
  tc_mp_word* temporary = arena;
  tc_mp_word* reduced = temporary + n;
  tc_mp_word* product = reduced + n;
  tc_mp_word* table = scratch + (required - TC_RSA_POWER_TABLE_WORDS(length * 8));
  tc_mp_from_be(p, modulus, length);
  tc_mp_from_be(c, input, length);
  tc_mp_from_be_padded(one, d.data, d.length, length);
  status = TC_RSA_INVALID;
  int private_exponent_is_valid = tc_rsa_private_exponent_check(one, p, n, temporary);
  TC_TEST_DECLASSIFY(private_exponent_is_valid);
  if (!private_exponent_is_valid || !tc_mp_subtract(temporary, c, p, n))
    goto cleanup;
  status = tc_rsa_sample_blinding(p, n, blind, inverse, arena, rng, work);
  if (status != TC_RSA_OK)
    goto cleanup;
  const tc_mp_word factor = tc_mp_montgomery_factor(p[0]);
  tc_mp_montgomery_r2(r2, p, n, reduced);
  memset(one, 0, length);
  one[0] = 1;
  const tc_mp_modulus field = {p, n, factor, product, reduced};
  tc_mp_montgomery(one, one, r2, &field);
  tc_mp_montgomery(blind, blind, r2, &field);
  tc_mp_montgomery(inverse, inverse, r2, &field);
  tc_mp_montgomery(c, c, r2, &field);
  const TC_bytes e = {exponent, exponent_length};
  tc_rsa_blind_input(result, c, blind, e, one, &field, temporary);
  tc_rsa_power(blind, result, d, length, one, &field, table, temporary);
  status = tc_rsa_unblind_verify(blind, inverse, c, e, one, &field, result, temporary, output);
cleanup:
  TC_secure_zero(scratch, required * sizeof *scratch);
  return status;
}

#endif

#if TC_RSA_VALIDATE_CRT_MASK
TC_RSA_result tc_rsa_crt_consistent(const tc_rsa_private_view* key, tc_mp_scratch area,
                                    uint32_t* work)
{
  const size_t length = key->public_key->modulus.length;
  const TC_bytes d_bytes = key->d, p_bytes = key->p, q_bytes = key->q;
  const TC_bytes dp_bytes = key->dp, dq_bytes = key->dq, inverse_bytes = key->q_inverse;
  tc_mp_word* const scratch = area.words;
  const size_t scratch_words = area.capacity;
  const size_t n = length / sizeof(tc_mp_word);
  const size_t required = TC_RSA_CRT_WORKSPACE_WORDS(length * 8);
  const uint32_t cost = TC_RSA_VALIDATE_CRT_WORK(length);
  if (scratch_words < required || *work < cost)
    return TC_RSA_LIMIT;
  *work -= (uint32_t)cost; /* cost <= *work, checked above. */
  tc_mp_word* p = scratch;
  tc_mp_word* q = p + n;
  tc_mp_word* d = q + n;
  tc_mp_word* value = d + n;
  tc_mp_word* product = value + n;
  tc_mp_word* remainder = product + 2 * n;
  tc_mp_word* temporary = remainder + n;
  tc_mp_from_be_padded(p, p_bytes.data, p_bytes.length, length);
  tc_mp_from_be_padded(q, q_bytes.data, q_bytes.length, length);
  tc_mp_from_be_padded(d, d_bytes.data, d_bytes.length, length);
  /* RFC 8017 3.2 requires odd prime factors. The low-limb decrement needs oddness. */
  if (!(p[0] & q[0] & 1u)) {
    TC_secure_zero(scratch, required * sizeof *scratch);
    return TC_RSA_INVALID;
  }
  --p[0];
  --q[0];
  const tc_mp_word* factors[] = {p, q};
  const TC_bytes exponents[] = {dp_bytes, dq_bytes};
  unsigned matches = 1;
  for (size_t i = 0; i < 2; ++i) {
    tc_mp_from_be_padded(value, exponents[i].data, exponents[i].length, length);
    tc_mp_reduce_words(remainder, d, n, factors[i], n, temporary);
    matches &= (unsigned)tc_mp_equal(value, remainder, n);
  }
  ++p[0];
  ++q[0];
  tc_mp_from_be_padded(value, inverse_bytes.data, inverse_bytes.length, length);
  matches &= tc_mp_subtract(temporary, value, p, n);
  tc_mp_multiply(product, q, value, n);
  tc_mp_reduce_words(remainder, product, 2 * n, p, n, temporary);
  tc_mp_word difference = remainder[0] ^ 1u;
  for (size_t i = 1; i < n; ++i)
    difference |= remainder[i];
  matches &= (unsigned)(difference == 0);
  TC_secure_zero(scratch, required * sizeof *scratch);
  return matches ? TC_RSA_OK : TC_RSA_INVALID;
}

#endif

#if TC_RSA_DERIVE_CRT_MASK
TC_RSA_result tc_rsa_crt_derive(const tc_rsa_private_view* key, tc_mp_scratch area, uint32_t* work,
                                tc_mp_word** dp_out, tc_mp_word** dq_out, tc_mp_word** inverse_out)
{
  const size_t length = key->public_key->modulus.length;
  const TC_bytes d_bytes = key->d;
  tc_mp_word* const scratch = area.words;
  const size_t scratch_words = area.capacity;
  const size_t n = length / sizeof(tc_mp_word), h = n / 2;
  const size_t prime_length = length / 2;
  const size_t required = TC_RSA_CRT_WORKSPACE_WORDS(length * 8);
  const uint32_t cost = TC_RSA_DERIVE_CRT_WORK(length);
  const TC_bytes fields[] = {key->p, key->q};
  if (scratch_words < required || *work < cost)
    return TC_RSA_LIMIT;
  *work -= (uint32_t)cost; /* cost <= *work, checked above. */
  tc_mp_word* p = scratch;
  tc_mp_word* q = p + h;
  tc_mp_word* d = q + h;
  tc_mp_word* dp = d + n;
  tc_mp_word* dq = dp + h;
  tc_mp_word* inverse = dq + h;
  tc_mp_word* arena = inverse + h;
  tc_mp_from_be_padded(p, fields[0].data, fields[0].length, prime_length);
  tc_mp_from_be_padded(q, fields[1].data, fields[1].length, prime_length);
  tc_mp_from_be_padded(d, d_bytes.data, d_bytes.length, length);
  if (!(p[0] & q[0] & 1u)) {
    TC_secure_zero(scratch, required * sizeof *scratch);
    return TC_RSA_INVALID;
  }
  --p[0];
  tc_mp_reduce_words(dp, d, n, p, h, arena);
  ++p[0];
  --q[0];
  tc_mp_reduce_words(dq, d, n, q, h, arena);
  ++q[0];
  tc_mp_reduce_words(arena, q, h, p, h, arena + h);
  if (!tc_mp_inverse(inverse, arena, p, h, arena + h)) {
    TC_secure_zero(scratch, required * sizeof *scratch);
    return TC_RSA_INVALID;
  }
  *dp_out = dp;
  *dq_out = dq;
  *inverse_out = inverse;
  return TC_RSA_OK;
}

#endif

#if TC_RSA_CRT_PRIVATE_MASK
/* Each pair of half-width operands occupies one modulus-width region.
 * Both prime operations reuse the same arithmetic scratch. */
typedef struct {
  size_t h;
  tc_mp_word* factors;
  tc_mp_word* residues;
  tc_mp_word* results;
  tc_mp_word* value;
  tc_mp_word* temporary;
} tc_rsa_crt_workspace;

static tc_mp_modulus tc_rsa_crt_field(const tc_rsa_crt_workspace* ws, size_t offset)
{
  const tc_mp_word* prime = ws->factors + offset;
  tc_mp_word* product = ws->temporary + ws->h;
  return (tc_mp_modulus){prime, ws->h, tc_mp_montgomery_factor(prime[0]), product,
                         product + 2 * ws->h + 2};
}

static void tc_rsa_crt_powers(const tc_rsa_crt_workspace* ws, const TC_bytes powers[2],
                              tc_mp_word* table)
{
  const size_t h = ws->h;
  const size_t length = h * sizeof(tc_mp_word);
  /* Reduce the blinded input into both prime fields before reusing value
   * for R^2 and one. The input is below n < p * R and n < q * R. */
  for (size_t i = 0; i < 2; ++i) {
    const tc_mp_modulus half = tc_rsa_crt_field(ws, i * h);
    memcpy(half.product, ws->value, 2 * length);
    tc_mp_montgomery_reduce(ws->residues + i * h, &half);
  }

  /* Process q first so R^2 mod p remains available for recombination. */
  tc_mp_word* r2 = ws->value;
  tc_mp_word* one = ws->value + h;
  for (size_t pass = 0; pass < 2; ++pass) {
    const size_t i = 1 - pass;
    const tc_mp_modulus half = tc_rsa_crt_field(ws, i * h);
    tc_mp_word* base = ws->residues + i * h;
    tc_mp_word* result = ws->results + i * h;
    tc_mp_montgomery_r2(r2, half.p, h, half.reduced);
    memset(one, 0, length);
    one[0] = 1;
    tc_mp_montgomery(one, one, r2, &half);
    /* Two multiplications by R^2 take the reduced input from x/R to xR. */
    tc_mp_montgomery(base, base, r2, &half);
    tc_mp_montgomery(base, base, r2, &half);
    tc_rsa_power(result, base, powers[i], length, one, &half, table, ws->temporary);
    memset(ws->temporary, 0, length);
    ws->temporary[0] = 1;
    tc_mp_montgomery(result, result, ws->temporary, &half);
  }
}

/* Garner recombination: m2 + q * ((m1-m2) * qInv mod p). m2 and the
 * product with qInv are below p * R, so the same reduction serves. */
static void tc_rsa_crt_recombine(const tc_rsa_crt_workspace* ws, TC_bytes inverse)
{
  const size_t h = ws->h;
  const size_t length = h * sizeof(tc_mp_word);
  const tc_mp_modulus prime = tc_rsa_crt_field(ws, 0);
  const tc_mp_word* m1 = ws->results;
  const tc_mp_word* m2 = ws->results + h;
  tc_mp_word* m2_mod_p = ws->residues;
  tc_mp_word* delta = ws->residues + h;
  const tc_mp_word* r2 = ws->value;
  tc_mp_word* q_inverse = ws->value + h;
  memcpy(prime.product, m2, length);
  memset(prime.product + h, 0, length);
  tc_mp_montgomery_reduce(m2_mod_p, &prime);
  tc_mp_montgomery(m2_mod_p, m2_mod_p, r2, &prime);
  tc_mp_sub_mod(delta, m1, m2_mod_p, prime.p, h);
  tc_mp_from_be_padded(q_inverse, inverse.data, inverse.length, length);
  tc_mp_multiply(prime.product, delta, q_inverse, h);
  tc_mp_montgomery_reduce(delta, &prime);
  tc_mp_montgomery(delta, delta, r2, &prime);

  /* R^2 and qInv are dead, so their storage now holds the full result. */
  tc_mp_multiply(ws->value, ws->factors + h, delta, h);
  tc_mp_wide carry = 0;
  for (size_t i = 0; i < 2 * h; ++i) {
    carry += (tc_mp_wide)ws->value[i] + (i < h ? m2[i] : 0);
    ws->value[i] = (tc_mp_word)carry;
    carry >>= TC_MP_WORD_BITS;
  }
}

TC_RSA_result tc_rsa_crt_private_operation(const tc_rsa_private_view* key, const uint8_t* input,
                                           uint8_t* output, const tc_rsa_random* rng,
                                           tc_mp_scratch area, uint32_t* work)
{
  const uint8_t* const modulus = key->public_key->modulus.data;
  const size_t length = key->public_key->modulus.length;
  const uint8_t* const exponent = key->public_key->exponent.data;
  const size_t exponent_length = key->public_key->exponent.length;
  const size_t max_attempts = rng->attempts;
  tc_mp_word* const scratch = area.words;
  const size_t scratch_words = area.capacity;
  TC_RSA_result status;
  const size_t n = length / sizeof(tc_mp_word), h = n / 2;
  const size_t prime_length = length / 2;
  const size_t required = TC_RSA_RAW_PRIVATE_WORKSPACE_WORDS(length * 8);
  const uint32_t operations = tc_rsa_private_base_cost(length, exponent_length, 1);
  const TC_bytes p = key->p, q = key->q, q_inverse = key->q_inverse;
  const TC_bytes powers[] = {key->dp, key->dq};
  if (!max_attempts || scratch_words < required || *work < operations)
    return TC_RSA_LIMIT;
  *work -= operations;

  tc_mp_word* n_words = scratch;
  tc_mp_word* c = n_words + n;
  tc_mp_word* factors = c + n;
  tc_mp_word* inverse = factors + n;
  tc_mp_word* residues = inverse + n;
  tc_mp_word* results = residues + n;
  tc_mp_word* value = results + n;
  tc_mp_word* arena = value + n;
  tc_mp_word* temporary = arena;
  tc_mp_word* reduced = temporary + n;
  tc_mp_word* product = reduced + n;
  tc_mp_word* table = scratch + (required - TC_RSA_POWER_TABLE_WORDS(length * 8));
  tc_mp_from_be(n_words, modulus, length);
  tc_mp_from_be(c, input, length);
  status = TC_RSA_INVALID;
  if (!tc_mp_subtract(temporary, c, n_words, n))
    goto cleanup;

  tc_mp_word* blind = factors;
  status = tc_rsa_sample_blinding(n_words, n, blind, inverse, arena, rng, work);
  if (status != TC_RSA_OK)
    goto cleanup;

  /* Blind modulo n before reducing into the two prime fields. */
  const tc_mp_word nf = tc_mp_montgomery_factor(n_words[0]);
  tc_mp_montgomery_r2(residues, n_words, n, reduced);
  memset(results, 0, length);
  results[0] = 1;
  const tc_mp_modulus field = {n_words, n, nf, product, reduced};
  tc_mp_montgomery(results, results, residues, &field);
  tc_mp_montgomery(blind, blind, residues, &field);
  tc_mp_montgomery(c, c, residues, &field);
  const TC_bytes e = {exponent, exponent_length};
  tc_rsa_blind_input(value, c, blind, e, results, &field, temporary);
  /* The encoded input remains available for the final fault check. Keep R² in
   * c while residues is reused for the two prime fields. */
  memcpy(c, residues, length);
  memset(temporary, 0, length);
  temporary[0] = 1;
  tc_mp_montgomery(value, value, temporary, &field);

  tc_mp_from_be_padded(factors, p.data, p.length, prime_length);
  tc_mp_from_be_padded(factors + h, q.data, q.length, prime_length);
  const tc_rsa_crt_workspace ws = {h, factors, residues, results, value, arena};
  tc_rsa_crt_powers(&ws, powers, table);
  tc_rsa_crt_recombine(&ws, q_inverse);

  /* Unblind modulo n and verify with the public exponent before publication.
   * c holds R^2 mod n: convert value, inverse and the input back into
   * Montgomery form. p and q are no longer needed, so factors holds the
   * input. */
  memset(results, 0, length);
  results[0] = 1;
  tc_mp_montgomery(results, results, c, &field);
  tc_mp_montgomery(value, value, c, &field);
  tc_mp_montgomery(inverse, inverse, c, &field);
  tc_mp_from_be(factors, input, length);
  tc_mp_montgomery(factors, factors, c, &field);
  status = tc_rsa_unblind_verify(value, inverse, factors, e, results, &field, residues, temporary,
                                 output);
cleanup:
  TC_secure_zero(scratch, required * sizeof *scratch);
  return status;
}

#endif

#if TC_RSA_SIGN_MASK || TC_RSA_OAEP_DECRYPT_MASK || TC_RSA_ENABLE_USE
TC_RSA_result tc_rsa_private_apply(const tc_rsa_private_view* key, const uint8_t* input,
                                   uint8_t* output, const tc_rsa_random* rng, tc_mp_scratch scratch,
                                   uint32_t* work)
{
#if TC_RSA_CRT_PRIVATE_MASK
  if (key->crt)
    return tc_rsa_crt_private_operation(key, input, output, rng, scratch, work);
#endif
#if TC_RSA_FULL_PRIVATE_MASK
  return tc_rsa_private_operation_magnitude(key->public_key, key->d, input, output, rng, scratch,
                                            work);
#else
  return TC_RSA_UNSUPPORTED;
#endif
}

#endif

#if TC_RSA_RAW_PRIVATE_MASK
TC_RSA_result TC_RSA_raw_private(const TC_RSA_public_key* key, TC_bytes private_exponent,
                                 TC_bytes input, TC_buffer output,
                                 const TC_RSA_workspace* workspace, TC_RSA_execution* execution)
{
  tc_rsa_storage storage;
  tc_rsa_storage_begin(&storage, workspace);
  tc_rsa_storage_output(&storage, output);
  tc_rsa_storage_write(&storage, execution, sizeof *execution);
  tc_rsa_storage_seal(&storage);
  tc_rsa_storage_public_key(&storage, key);
  tc_rsa_storage_required(&storage, private_exponent);
  tc_rsa_storage_required(&storage, input);
  TC_RSA_result result = tc_rsa_storage_finish(&storage);
  if (result != TC_RSA_OK)
    return result;
  if (!execution->random.fill)
    return TC_RSA_ARGUMENT;
  const size_t length = key->modulus.length;
  if (!(TC_RSA_RAW_PRIVATE_MASK & tc_rsa_modulus_mask(length)))
    return TC_RSA_UNSUPPORTED;
  result = tc_rsa_public_key_check(key);
  if (result != TC_RSA_OK)
    return result;
  if (!private_exponent.length || private_exponent.length > length || input.length != length)
    return TC_RSA_INVALID;
  /* Preflight every allowed blinding attempt before private arithmetic. */
  const uint32_t cost =
      TC_RSA_private_work(&(TC_RSA_private_key){*key, private_exponent, {NULL, 0}, {NULL, 0}, NULL},
                          execution->random_attempts);
  if (!cost || output.capacity < length ||
      workspace->capacity < TC_RSA_RAW_PRIVATE_WORKSPACE_WORDS(length * 8) ||
      execution->work.remaining < cost)
    return TC_RSA_LIMIT;
  return tc_rsa_private_operation_magnitude(
      key, private_exponent, input.data, output.data,
      &(tc_rsa_random){execution->random, execution->random_attempts},
      (tc_mp_scratch){workspace->words, workspace->capacity}, &execution->work.remaining);
}

#endif

#if TC_RSA_VALIDATE_CRT_MASK
TC_RSA_result TC_RSA_validate_crt(const TC_RSA_private_key* key, const TC_RSA_crt* crt,
                                  const TC_RSA_workspace* workspace, TC_work_budget* work)
{
  tc_rsa_private_view view = {0};
  tc_rsa_storage storage;
  tc_rsa_storage_begin(&storage, workspace);
  tc_rsa_storage_write(&storage, work, sizeof *work);
  tc_rsa_storage_seal(&storage);
  tc_rsa_storage_private_key(&storage, key);
  tc_rsa_storage_crt(&storage, crt);
  TC_RSA_result result = tc_rsa_storage_finish(&storage);
  if (result == TC_RSA_OK) {
    if (!(TC_RSA_VALIDATE_CRT_MASK & tc_rsa_modulus_mask(key->public_key.modulus.length)))
      return TC_RSA_UNSUPPORTED;
    result = tc_rsa_private_view_init(key, crt, &view);
  }
  if (result != TC_RSA_OK)
    return result;
  return tc_rsa_crt_consistent(&view, (tc_mp_scratch){workspace->words, workspace->capacity},
                               &work->remaining);
}

#endif

#if TC_RSA_DERIVE_CRT_MASK
TC_RSA_result TC_RSA_derive_crt(const TC_RSA_private_key* key, const TC_RSA_crt_output* output,
                                const TC_RSA_workspace* workspace, TC_work_budget* work)
{
  tc_rsa_private_view view = {0};
  tc_rsa_storage storage;
  if (!output)
    return TC_RSA_ARGUMENT;
  tc_rsa_storage_begin(&storage, workspace);
  tc_rsa_storage_output(&storage, output->dp);
  tc_rsa_storage_output(&storage, output->dq);
  tc_rsa_storage_output(&storage, output->q_inverse);
  tc_rsa_storage_write(&storage, work, sizeof *work);
  tc_rsa_storage_seal(&storage);
  tc_rsa_storage_input(&storage, output, sizeof *output);
  tc_rsa_storage_private_key(&storage, key);
  TC_RSA_result status = tc_rsa_storage_finish(&storage);
  if (status == TC_RSA_OK) {
    if (!(TC_RSA_DERIVE_CRT_MASK & tc_rsa_modulus_mask(key->public_key.modulus.length)))
      return TC_RSA_UNSUPPORTED;
    status = tc_rsa_private_view_init(key, NULL, &view);
  }
  if (status != TC_RSA_OK)
    return status;
  const size_t length = key->public_key.modulus.length, prime_length = length / 2;
  const size_t required = TC_RSA_CRT_WORKSPACE_WORDS(length * 8);
  if (output->dp.capacity < prime_length || output->dq.capacity < prime_length ||
      output->q_inverse.capacity < prime_length)
    return TC_RSA_LIMIT;
  tc_mp_word *dp, *dq, *inverse;
  status = tc_rsa_crt_derive(&view, (tc_mp_scratch){workspace->words, workspace->capacity},
                             &work->remaining, &dp, &dq, &inverse);
  if (status == TC_RSA_OK) {
    tc_mp_to_be(output->dp.data, dp, prime_length);
    tc_mp_to_be(output->dq.data, dq, prime_length);
    tc_mp_to_be(output->q_inverse.data, inverse, prime_length);
    TC_secure_zero(workspace->words, required * sizeof *workspace->words);
  }
  return status;
}

#endif

#if TC_RSA_VALIDATE_KEY_MASK
int TC_RSA_exponent_in_fips_range(TC_bytes exponent)
{
  return tc_internal_span_valid(exponent.data, exponent.length) &&
         tc_rsa_exponent_fips(exponent.data, exponent.length);
}

uint32_t TC_RSA_validation_work(size_t bits, size_t attempts)
{
  uint32_t cost;
  if (bits % 8 || attempts < TC_RSA_VALIDATION_ROUNDS ||
      !(TC_RSA_VALIDATE_KEY_MASK & tc_rsa_modulus_mask(bits / 8)) ||
      !tc_rsa_validation_cost(bits / 8, TC_RSA_VALIDATION_ROUNDS, attempts, &cost))
    return 0;
  return cost;
}

TC_RSA_result TC_RSA_validate_private_key(const TC_RSA_private_key* key,
                                          TC_RSA_exponent_policy exponent_policy,
                                          const TC_RSA_workspace* workspace,
                                          TC_RSA_execution* execution)
{
  tc_rsa_private_view view = {0};
  tc_rsa_storage storage;
  if (exponent_policy != TC_RSA_EXPONENT_FIPS && exponent_policy != TC_RSA_EXPONENT_ANY_ODD)
    return TC_RSA_ARGUMENT;
  tc_rsa_storage_begin(&storage, workspace);
  tc_rsa_storage_write(&storage, execution, sizeof *execution);
  tc_rsa_storage_seal(&storage);
  tc_rsa_storage_private_key(&storage, key);
  TC_RSA_result result = tc_rsa_storage_finish(&storage);
  if (result == TC_RSA_OK && !execution->random.fill)
    result = TC_RSA_ARGUMENT;
  if (result == TC_RSA_OK) {
    if (!(TC_RSA_VALIDATE_KEY_MASK & tc_rsa_modulus_mask(key->public_key.modulus.length)))
      return TC_RSA_UNSUPPORTED;
    result = tc_rsa_private_view_init(key, NULL, &view);
  }
  if (result != TC_RSA_OK)
    return result;
  const tc_rsa_random rng = {execution->random, execution->random_attempts};
  return tc_rsa_private_magnitudes_check(&view, exponent_policy, TC_RSA_VALIDATION_ROUNDS, &rng,
                                         (tc_mp_scratch){workspace->words, workspace->capacity},
                                         &execution->work.remaining);
}

#endif

#if TC_RSA_SIGN_MASK
/* Arguments shared by both signature schemes. */
typedef struct {
  const TC_RSA_private_key* key;
  TC_bytes options;
  TC_hash_algorithm hash;
  TC_bytes digest;
  const TC_RSA_workspace* workspace;
  TC_buffer signature;
  TC_RSA_execution* execution;
} tc_rsa_sign_call;

/* Storage, digest-length and key checks, including the key's optional CRT
 * values. view holds the checked key on OK. */
static TC_RSA_result tc_rsa_sign_check(const tc_rsa_sign_call* call, tc_rsa_private_view* view)
{
  const TC_RSA_private_key* key = call->key;
  tc_rsa_storage storage;
  tc_rsa_storage_begin(&storage, call->workspace);
  tc_rsa_storage_output(&storage, call->signature);
  tc_rsa_storage_write(&storage, call->execution, sizeof *call->execution);
  tc_rsa_storage_seal(&storage);
  tc_rsa_storage_required(&storage, call->options);
  tc_rsa_storage_private_key(&storage, key);
#if TC_RSA_CRT_PRIVATE_MASK
  if (key && key->crt)
    tc_rsa_storage_crt(&storage, key->crt);
#endif
  tc_rsa_storage_required(&storage, call->digest);
  TC_RSA_result status = tc_rsa_storage_finish(&storage);
  if (status == TC_RSA_OK && !call->execution->random.fill)
    status = TC_RSA_ARGUMENT;
  if (status == TC_RSA_OK)
    status = tc_rsa_digest_length_check(call->hash, call->digest.length);
  if (status == TC_RSA_OK) {
#if TC_RSA_CRT_PRIVATE_MASK
    status = tc_rsa_private_view_init(key, key->crt, view);
#else
    if (key->crt)
      return TC_RSA_UNSUPPORTED;
    status = tc_rsa_private_view_init(key, NULL, view);
#endif
  }
  return status;
}

static uint32_t tc_rsa_sign_work(const TC_RSA_private_key* key, size_t attempts, size_t encode_cost)
{
  const uint32_t private_cost = TC_RSA_private_work(key, attempts);
  if (!private_cost || encode_cost > UINT32_MAX - private_cost)
    return 0;
  return private_cost + (uint32_t)encode_cost;
}

/* Check signature capacity, scratch and work before requesting randomness.
 * The budget covers encoding and all permitted blinding attempts. */
static TC_RSA_result tc_rsa_sign_limits(const tc_rsa_sign_call* call,
                                        const tc_rsa_private_view* view, size_t encode_cost)
{
  const size_t length = view->public_key->modulus.length;
  const uint32_t cost = tc_rsa_sign_work(call->key, call->execution->random_attempts, encode_cost);
  if (call->signature.capacity < length ||
      call->workspace->capacity < TC_RSA_SIGN_WORKSPACE_WORDS(length * 8) || !cost ||
      call->execution->work.remaining < cost)
    return TC_RSA_LIMIT;
  return TC_RSA_OK;
}

/* The encoded message sits after the private operation's scratch, in the
 * last n limbs of the signing workspace. */
static uint8_t* tc_rsa_sign_message(const TC_RSA_workspace* workspace, size_t length)
{
  return (uint8_t*)(workspace->words + TC_RSA_RAW_PRIVATE_WORKSPACE_WORDS(length * 8));
}

/* Apply the private key to the encoded message and publish exactly the
 * modulus length. */
static TC_RSA_result tc_rsa_sign_encoded(const tc_rsa_sign_call* call,
                                         const tc_rsa_private_view* view)
{
  const size_t length = view->public_key->modulus.length;
  const tc_rsa_random rng = {call->execution->random, call->execution->random_attempts};
  return tc_rsa_private_apply(
      view, tc_rsa_sign_message(call->workspace, length), call->signature.data, &rng,
      (tc_mp_scratch){call->workspace->words, TC_RSA_RAW_PRIVATE_WORKSPACE_WORDS(length * 8)},
      &call->execution->work.remaining);
}

#if TC_RSA_SIGN_V15_MASK
static TC_RSA_result tc_rsa_sign_v15_parameters(const TC_RSA_private_key* key,
                                                TC_hash_algorithm hash, tc_hash_info* info)
{
  const size_t length = key->public_key.modulus.length;
  const tc_rsa_v15_widths widths = tc_rsa_v15_selection(hash);
  if (!((key->crt ? widths.sign_crt : widths.sign_full) & tc_rsa_modulus_mask(length)))
    return TC_RSA_UNSUPPORTED;
  if (!tc_hash_info_get(hash, info))
    return TC_RSA_UNSUPPORTED;
  return tc_rsa_v15_size(length, info->digest_info.length, info->digest_length) ? TC_RSA_OK
                                                                                : TC_RSA_INVALID;
}

uint32_t TC_RSA_sign_v15_work(const TC_RSA_private_key* key, const TC_RSA_v15_options* options,
                              size_t attempts)
{
  tc_hash_info info;
  if (!key || !options || tc_rsa_public_key_check(&key->public_key) != TC_RSA_OK ||
      tc_rsa_sign_v15_parameters(key, options->hash, &info) != TC_RSA_OK)
    return 0;
  return tc_rsa_sign_work(key, attempts, key->public_key.modulus.length);
}

/* RFC 8017 section 8.2.1: EMSA-PKCS1-v1_5 encoding, then RSASP1. */
TC_RSA_result TC_RSA_sign_v15_digest(const TC_RSA_private_key* key,
                                     const TC_RSA_v15_options* options, TC_bytes digest,
                                     TC_buffer signature, const TC_RSA_workspace* workspace,
                                     TC_RSA_execution* execution)
{
  tc_hash_info info;
  tc_rsa_private_view view = {0};
  if (!options)
    return TC_RSA_ARGUMENT;
  const tc_rsa_sign_call call = {key,           {(const uint8_t*)options, sizeof *options},
                                 options->hash, digest,
                                 workspace,     signature,
                                 execution};
  TC_RSA_result status = tc_rsa_sign_check(&call, &view);
  if (status != TC_RSA_OK)
    return status;
  const size_t length = key->public_key.modulus.length;
  status = tc_rsa_sign_v15_parameters(key, options->hash, &info);
  if (status != TC_RSA_OK)
    return status;
  status = tc_rsa_sign_limits(&call, &view, length);
  if (status != TC_RSA_OK)
    return status;
  execution->work.remaining -= (uint32_t)length;
  if (tc_rsa_v15_encode(tc_rsa_sign_message(workspace, length), length, info.digest_info.data,
                        info.digest_info.length, digest.data, digest.length) != TC_OK)
    status = TC_RSA_ARGUMENT;
  else
    status = tc_rsa_sign_encoded(&call, &view);
  TC_secure_zero(workspace->words, TC_RSA_SIGN_WORKSPACE_WORDS(length * 8) * sizeof(TC_RSA_word));
  return status;
}

#endif

#if TC_RSA_ENABLE_USE || TC_RSA_PSS_SIGN_MASK
static TC_RSA_result tc_rsa_sign_pss_encoding_work(size_t length, int crt,
                                                   const TC_RSA_pss_options* options, size_t* cost)
{
  const uint32_t pairs = crt ? TC_RSA_HASH_PAIRS_AT(PSS_SIGN_CRT, length)
                             : TC_RSA_HASH_PAIRS_AT(PSS_SIGN_FULL, length);
  if (!tc_rsa_hash_pair_enabled(pairs, options->hash, options->mgf_hash))
    return TC_RSA_UNSUPPORTED;
  const TC_RSA_result status = tc_rsa_pss_cost(length, length * 8 - 1, options->hash,
                                               options->mgf_hash, options->salt_length, cost);
  if (status != TC_RSA_OK)
    return status;
  if (options->salt_length) {
    if (*cost == SIZE_MAX)
      return TC_RSA_LIMIT;
    ++*cost;
  }
  return TC_RSA_OK;
}

uint32_t TC_RSA_sign_pss_work(const TC_RSA_private_key* key, const TC_RSA_pss_options* options,
                              size_t attempts)
{
  size_t encode_cost = 0;
  if (!key || !options || tc_rsa_public_key_check(&key->public_key) != TC_RSA_OK ||
      tc_rsa_sign_pss_encoding_work(key->public_key.modulus.length, key->crt != NULL, options,
                                    &encode_cost) != TC_RSA_OK)
    return 0;
  return tc_rsa_sign_work(key, attempts, encode_cost);
}

/* RFC 8017 section 8.1.1: EMSA-PSS encoding with a fresh salt, then RSASP1. */
TC_RSA_result TC_RSA_sign_pss_digest(const TC_RSA_private_key* key,
                                     const TC_RSA_pss_options* options, TC_bytes digest,
                                     TC_buffer signature, const TC_RSA_workspace* workspace,
                                     TC_RSA_execution* execution)
{
  tc_rsa_private_view view = {0};
  size_t encode_cost;
  if (!options)
    return TC_RSA_ARGUMENT;
  const tc_rsa_sign_call call = {key,           {(const uint8_t*)options, sizeof *options},
                                 options->hash, digest,
                                 workspace,     signature,
                                 execution};
  TC_RSA_result status = tc_rsa_sign_check(&call, &view);
  if (status != TC_RSA_OK)
    return status;
  const size_t length = key->public_key.modulus.length;
  const size_t salt_length = options->salt_length;
  status = tc_rsa_sign_pss_encoding_work(length, view.crt, options, &encode_cost);
  if (status != TC_RSA_OK)
    return status;
  status = tc_rsa_sign_limits(&call, &view, encode_cost);
  if (status != TC_RSA_OK)
    return status;
  TC_hash_context hash_workspace;
  uint8_t block[64];
  /* The salt occupies scratch that the private operation reuses later. */
  uint8_t* salt = (uint8_t*)workspace->words;
  if (salt_length) {
    --execution->work.remaining;
    if (execution->random.fill(execution->random.context, salt, salt_length) != TC_OK) {
      status = TC_RSA_ERROR;
      goto cleanup;
    }
  }
  status =
      tc_rsa_pss_encode(options, (TC_buffer){tc_rsa_sign_message(workspace, length), length},
                        length * 8 - 1, digest, (TC_bytes){salt, salt_length},
                        (tc_rsa_hash_scratch){block, &hash_workspace}, &execution->work.remaining);
  if (status == TC_RSA_OK)
    status = tc_rsa_sign_encoded(&call, &view);
cleanup:
  TC_secure_zero(workspace->words, TC_RSA_SIGN_WORKSPACE_WORDS(length * 8) * sizeof(TC_RSA_word));
  TC_secure_zero(block, sizeof block);
  TC_secure_zero(&hash_workspace, sizeof hash_workspace);
  return status;
}
#endif
#endif
#endif
