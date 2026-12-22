/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Incremental RSA key generation (FIPS 186-5 appendices A.1.1 and A.1.3). */
#include <tiny_crypto/rsa.h>
#if TC_RSA_GENERATE_MASK
#define TC_MP_WORD_BITS TC_RSA_WORD_BITS
#include "rsa_internal.h"
#include "mp_inverse_internal.h"
#include "rsa_prime_internal.h"

/* The derivation multiplies limbs by a 17-bit value, so the product needs a
 * 64-bit accumulator at narrow limb widths and the wide type at 64 bits. */
#if TC_MP_WORD_BITS == 64
typedef tc_mp_wide tc_rsa_keygen_product;
#else
typedef uint64_t tc_rsa_keygen_product;
#endif

enum {
  TC_RSA_KEYGEN_EMPTY = 0,
  TC_RSA_KEYGEN_P_NEW,
  TC_RSA_KEYGEN_P_PREPARE,
  TC_RSA_KEYGEN_P_ROUND,
  TC_RSA_KEYGEN_Q_NEW,
  TC_RSA_KEYGEN_Q_PREPARE,
  TC_RSA_KEYGEN_Q_ROUND,
  TC_RSA_KEYGEN_DERIVE
};

/* Cheap candidate filtering avoids almost all expensive strong tests.
 * Small odd primes are grouped into 32-bit products < 2^31 so each group needs
 * one constant-time full-candidate reduction. Each prime divisibility check
 * uses Granlund-Montgomery exact multiplication (rem * p^-1 mod 2^32 <=
 * floor((2^32 - 1) / p)) so no variable-time division touches a secret residue. */
static int tc_rsa_keygen_candidate_filter(const uint8_t* candidate, size_t length)
{
  static const struct {
    uint32_t inv;
    uint32_t max_q;
  } tests[] = {
      {UINT32_C(0xaaaaaaab), UINT32_C(0x55555555)}, /* 3 */
      {UINT32_C(0xcccccccd), UINT32_C(0x33333333)}, /* 5 */
      {UINT32_C(0xb6db6db7), UINT32_C(0x24924924)}, /* 7 */
      {UINT32_C(0xba2e8ba3), UINT32_C(0x1745d174)}, /* 11 */
      {UINT32_C(0xc4ec4ec5), UINT32_C(0x13b13b13)}, /* 13 */
      {UINT32_C(0xf0f0f0f1), UINT32_C(0x0f0f0f0f)}, /* 17 */
      {UINT32_C(0x286bca1b), UINT32_C(0x0d79435e)}, /* 19 */
      {UINT32_C(0xe9bd37a7), UINT32_C(0x0b21642c)}, /* 23 */
      {UINT32_C(0x4f72c235), UINT32_C(0x08d3dcb0)}, /* 29 */
      {UINT32_C(0xbdef7bdf), UINT32_C(0x08421084)}, /* 31 */
      {UINT32_C(0x914c1bad), UINT32_C(0x06eb3e45)}, /* 37 */
      {UINT32_C(0xc18f9c19), UINT32_C(0x063e7063)}, /* 41 */
      {UINT32_C(0x2fa0be83), UINT32_C(0x05f417d0)}, /* 43 */
      {UINT32_C(0x677d46cf), UINT32_C(0x0572620a)}, /* 47 */
      {UINT32_C(0x8c13521d), UINT32_C(0x04d4873e)}, /* 53 */
      {UINT32_C(0xa08ad8f3), UINT32_C(0x0456c797)}, /* 59 */
      {UINT32_C(0xc10c9715), UINT32_C(0x04325c53)}, /* 61 */
      {UINT32_C(0x07a44c6b), UINT32_C(0x03d22635)}, /* 67 */
      {UINT32_C(0xe327a977), UINT32_C(0x039b0ad1)}, /* 71 */
      {UINT32_C(0xc7e3f1f9), UINT32_C(0x0381c0e0)}, /* 73 */
      {UINT32_C(0x613716af), UINT32_C(0x033d91d2)}, /* 79 */
      {UINT32_C(0x2b2e43db), UINT32_C(0x03159721)}, /* 83 */
      {UINT32_C(0xfa3f47e9), UINT32_C(0x02e05c0b)}, /* 89 */
      {UINT32_C(0x5f02a3a1), UINT32_C(0x02a3a0fd)}, /* 97 */
      {UINT32_C(0x7c32b16d), UINT32_C(0x0288df0c)}, /* 101 */
      {UINT32_C(0xd3431b57), UINT32_C(0x027c4597)}, /* 103 */
      {UINT32_C(0x8d28ac43), UINT32_C(0x02647c69)}, /* 107 */
      {UINT32_C(0xda6c0965), UINT32_C(0x02593f69)}, /* 109 */
      {UINT32_C(0x0fdbc091), UINT32_C(0x0243f6f0)}, /* 113 */
      {UINT32_C(0xefdfbf7f), UINT32_C(0x02040810)}, /* 127 */
      {UINT32_C(0xc9484e2b), UINT32_C(0x01f44659)}, /* 131 */
      {UINT32_C(0x077975b9), UINT32_C(0x01de5d6e)}, /* 137 */
      {UINT32_C(0x70586723), UINT32_C(0x01d77b65)}, /* 139 */
      {UINT32_C(0x8ce2cabd), UINT32_C(0x01b7d6c3)}, /* 149 */
      {UINT32_C(0xbf937f27), UINT32_C(0x01b20364)}, /* 151 */
      {UINT32_C(0x2c0685b5), UINT32_C(0x01a16d3f)}, /* 157 */
      {UINT32_C(0x451ab30b), UINT32_C(0x01920fb4)}, /* 163 */
      {UINT32_C(0xdb35a717), UINT32_C(0x01886e5f)}, /* 167 */
      {UINT32_C(0x0d516325), UINT32_C(0x017ad220)}, /* 173 */
      {UINT32_C(0xd962ae7b), UINT32_C(0x016e1f76)}, /* 179 */
      {UINT32_C(0x10f8ed9d), UINT32_C(0x016a13cd)}, /* 181 */
      {UINT32_C(0xee936f3f), UINT32_C(0x01571ed3)}, /* 191 */
      {UINT32_C(0x90948f41), UINT32_C(0x01539094)}, /* 193 */
      {UINT32_C(0x3d137e0d), UINT32_C(0x014cab88)}, /* 197 */
      {UINT32_C(0xef46c0f7), UINT32_C(0x0149539e)}, /* 199 */
      {UINT32_C(0x6e68575b), UINT32_C(0x013698df)}, /* 211 */
      {UINT32_C(0xdb43bb1f), UINT32_C(0x0125e227)}, /* 223 */
      {UINT32_C(0x9ba144cb), UINT32_C(0x0120b470)}, /* 227 */
      {UINT32_C(0x478bbced), UINT32_C(0x011e2ef3)}, /* 229 */
      {UINT32_C(0x1fdcd759), UINT32_C(0x01194538)}, /* 233 */
      {UINT32_C(0x437b2e0f), UINT32_C(0x0112358e)}, /* 239 */
      {UINT32_C(0x10fef011), UINT32_C(0x010fef01)}, /* 241 */
      {UINT32_C(0x9a020a33), UINT32_C(0x0105197f)}, /* 251 */
  };
  static const struct {
    uint32_t product;
    uint8_t start;
    uint8_t count;
  } groups[] = {
      {UINT32_C(111546435), 0, 8},   {UINT32_C(58642669), 8, 5},   {UINT32_C(600662303), 13, 5},
      {UINT32_C(33984931), 18, 4},   {UINT32_C(89809099), 22, 4},  {UINT32_C(167375713), 26, 4},
      {UINT32_C(371700317), 30, 4},  {UINT32_C(645328247), 34, 4}, {UINT32_C(1070560157), 38, 4},
      {UINT32_C(1596463769), 42, 4}, {UINT32_C(11592209), 46, 3},  {UINT32_C(13420567), 49, 3},
      {UINT32_C(251), 52, 1},
  };
  for (size_t g = 0; g < sizeof groups / sizeof *groups; ++g) {
    const uint32_t rem = tc_mp_mod_u32_be(candidate, length, groups[g].product);
    for (size_t i = groups[g].start; i < (size_t)groups[g].start + groups[g].count; ++i)
      if ((uint32_t)(rem * tests[i].inv) <= tests[i].max_q)
        return 0;
  }
  /* FIPS 186-5 A.1.1 2(a): p - 1 is coprime to the prime e, so p mod e != 1. */
  return tc_mp_mod_u32_be(candidate, length, TC_RSA_KEYGEN_PUBLIC_EXPONENT) != 1;
}

/* value mod divisor for a public 1 < divisor < 2^31, in time independent of
 * value. */
static uint32_t tc_rsa_keygen_mod_u64(uint64_t value, uint32_t divisor)
{
  uint32_t remainder = 0;
  for (unsigned bit = 64; bit; --bit)
    /* Only the remainder is needed. The quotient bit is discarded. */
    (void)tc_mp_mod_u32_step(&remainder, (unsigned)(value >> (bit - 1)), divisor);
  return remainder;
}

/* value^-1 mod 65537 for 0 < value < 65537. 65537 is prime, so a fixed
 * square-and-multiply chain computes value^(65537-2). */
static uint32_t tc_rsa_keygen_inverse_65537(uint32_t value)
{
  uint32_t result = 1;
  for (unsigned bit = 0; bit < 16; ++bit) {
    result = tc_rsa_keygen_mod_u64((uint64_t)result * result, TC_RSA_KEYGEN_PUBLIC_EXPONENT);
    result = tc_rsa_keygen_mod_u64((uint64_t)result * value, TC_RSA_KEYGEN_PUBLIC_EXPONENT);
  }
  return result;
}

/* Derive n and d = e^-1 mod LCM(p-1, q-1) from retained prime bytes
 * (FIPS 186-5 A.1.1 3). scratch has 6n+2 limbs, n = 2 * prime_length / limb
 * size. Every step runs in time that depends only on the key size. Returns 0
 * when d <= 2^(nlen/2). The caller then generates new primes. Results remain
 * in scratch until publication. */
static int tc_rsa_keygen_derive(const uint8_t* p_bytes, const uint8_t* q_bytes, size_t prime_length,
                                tc_mp_word* scratch, tc_mp_word** modulus_out, tc_mp_word** d_out)
{
  const size_t h = prime_length / sizeof(tc_mp_word), n = 2 * h;
  const size_t extra = (16 + TC_MP_WORD_BITS - 1) / TC_MP_WORD_BITS;
  tc_mp_word* p = scratch;            /* h limbs */
  tc_mp_word* q = p + h;              /* h limbs */
  tc_mp_word* modulus = q + h;        /* n limbs: phi, then n */
  tc_mp_word* gcd = modulus + n;      /* n limbs */
  tc_mp_word* remainder = gcd + n;    /* n limbs, gcd scratch */
  tc_mp_word* lambda = remainder + n; /* n limbs, gcd scratch */
  tc_mp_word* d = lambda + n;         /* n + extra limbs */
  tc_mp_from_be(p, p_bytes, prime_length);
  tc_mp_from_be(q, q_bytes, prime_length);
  --p[0];
  --q[0];                           /* Both primes are odd, so the decrement needs no borrow. */
  tc_mp_multiply(modulus, p, q, h); /* phi = (p-1)(q-1) */
  memset(gcd, 0, n * sizeof *gcd);
  tc_mp_gcd(gcd, p, q, h, remainder);
  /* LCM(p-1, q-1) = phi / gcd(p-1, q-1). The division is exact. */
  tc_mp_divide_words(lambda, remainder, modulus, n, gcd, n, d);
  ++p[0];
  ++q[0];
  tc_mp_multiply(modulus, p, q, h);
  /* e d = 1 + lambda k with k = -lambda^-1 mod e, so d = (lambda k + 1) / e. */
  const uint32_t residue = tc_mp_divide_u32(NULL, lambda, n, TC_RSA_KEYGEN_PUBLIC_EXPONENT);
  const uint32_t multiplier = TC_RSA_KEYGEN_PUBLIC_EXPONENT - tc_rsa_keygen_inverse_65537(residue);
  tc_rsa_keygen_product carry = 1;
  for (size_t i = 0; i < n; ++i) {
    carry += (tc_rsa_keygen_product)lambda[i] * multiplier;
    d[i] = (tc_mp_word)carry;
    carry >>= TC_MP_WORD_BITS;
  }
  for (size_t i = 0; i < extra; ++i) {
    d[n + i] = (tc_mp_word)carry;
    carry >>= TC_MP_WORD_BITS;
  }
  tc_mp_divide_u32(d, d, n + extra, TC_RSA_KEYGEN_PUBLIC_EXPONENT);
  /* d > 2^(nlen/2) exactly when d - (2^(nlen/2) + 1) does not borrow. */
  memset(gcd, 0, n * sizeof *gcd);
  gcd[0] = 1;
  gcd[h] = 1;
  const tc_mp_word small = tc_mp_subtract(remainder, d, gcd, n);
  *modulus_out = modulus;
  *d_out = d;
  return small == 0;
}

#define TC_RSA_KEYGEN_MARKER UINT32_C(0x524b4731)

/* Argument check: present, aligned and describable storage, with the state,
 * output metadata, workspace and output buffers pairwise disjoint. Sizes are
 * checked separately so a short buffer returns LIMIT. */
static int tc_rsa_keygen_storage_check(const TC_RSA_keygen_state* state,
                                       const TC_RSA_keygen_output* output,
                                       const TC_RSA_workspace* workspace)
{
  const TC_buffer buffers[] = {output->modulus, output->exponent, output->d, output->p, output->q};
  if (!workspace->words || (uintptr_t)workspace->words % sizeof(TC_RSA_word) ||
      workspace->capacity > SIZE_MAX / sizeof *workspace->words)
    return 0;
  for (size_t i = 0; i < sizeof buffers / sizeof *buffers; ++i) {
    if (!buffers[i].data)
      return 0;
    if (!tc_internal_ranges_disjoint(buffers[i].data, buffers[i].capacity, state, sizeof *state) ||
        !tc_internal_ranges_disjoint(buffers[i].data, buffers[i].capacity, output,
                                     sizeof *output) ||
        !tc_internal_ranges_disjoint(buffers[i].data, buffers[i].capacity, workspace,
                                     sizeof *workspace) ||
        !tc_internal_ranges_disjoint(buffers[i].data, buffers[i].capacity, workspace->words,
                                     workspace->capacity * sizeof *workspace->words))
      return 0;
    for (size_t j = 0; j < i; ++j)
      if (!tc_internal_ranges_disjoint(buffers[i].data, buffers[i].capacity, buffers[j].data,
                                       buffers[j].capacity))
        return 0;
  }
  const size_t words_size = workspace->capacity * sizeof *workspace->words;
  return tc_internal_ranges_disjoint(state, sizeof *state, workspace, sizeof *workspace) &&
         tc_internal_ranges_disjoint(state, sizeof *state, workspace->words, words_size) &&
         tc_internal_ranges_disjoint(state, sizeof *state, output, sizeof *output) &&
         tc_internal_ranges_disjoint(output, sizeof *output, workspace, sizeof *workspace) &&
         tc_internal_ranges_disjoint(output, sizeof *output, workspace->words, words_size) &&
         tc_internal_ranges_disjoint(workspace, sizeof *workspace, workspace->words, words_size);
}

uint32_t TC_RSA_keygen_step_work(size_t bits)
{
  return TC_RSA_workspace_words(TC_RSA_OPERATION_KEYGEN, bits)
             ? (uint32_t)TC_RSA_KEYGEN_STEP_WORK(bits)
             : 0;
}

TC_RSA_result TC_RSA_keygen_init(TC_RSA_keygen_state* state, size_t bits,
                                 const TC_RSA_keygen_output* output, TC_RSA_keygen_limits limits,
                                 const TC_RSA_workspace* workspace)
{
  if (!state || !output || !workspace)
    return TC_RSA_ARGUMENT;
  if (state->marker == TC_RSA_KEYGEN_MARKER ||
      !tc_rsa_keygen_storage_check(state, output, workspace))
    return TC_RSA_ARGUMENT;
  if (!TC_RSA_workspace_words(TC_RSA_OPERATION_KEYGEN, bits))
    return TC_RSA_UNSUPPORTED;
  if (!limits.candidate_attempts || !limits.random_requests)
    return TC_RSA_LIMIT;
  const size_t length = bits / 8, prime_length = length / 2;
  if (workspace->capacity < TC_RSA_KEYGEN_WORKSPACE_WORDS(bits) ||
      output->modulus.capacity < length || output->exponent.capacity < 3 ||
      output->d.capacity < length || output->p.capacity < prime_length ||
      output->q.capacity < prime_length)
    return TC_RSA_LIMIT;
  TC_RSA_keygen_state initialized;
  memset(&initialized, 0, sizeof initialized);
  initialized.workspace = *workspace;
  initialized.output = *output;
  initialized.marker = TC_RSA_KEYGEN_MARKER;
  initialized.bits = (uint32_t)bits;
  initialized.candidate_limit = limits.candidate_attempts;
  initialized.random_limit = limits.random_requests;
  initialized.phase = TC_RSA_KEYGEN_P_NEW;
  TC_secure_zero(workspace->words, TC_RSA_KEYGEN_WORKSPACE_WORDS(bits) * sizeof *workspace->words);
  *state = initialized;
  return TC_RSA_OK;
}

/* The state's key size. TC_RSA_keygen_init stores a supported size, which
 * fits size_t. A larger value maps to 0, which no operation supports. */
static size_t tc_rsa_keygen_bits(const TC_RSA_keygen_state* state)
{
#if SIZE_MAX < UINT32_MAX
  if (state->bits > SIZE_MAX)
    return 0;
#endif
  return (size_t)state->bits;
}

void TC_RSA_keygen_clear(TC_RSA_keygen_state* state)
{
  if (!state)
    return;
  const size_t bits = tc_rsa_keygen_bits(state);
  if (state->marker == TC_RSA_KEYGEN_MARKER &&
      TC_RSA_workspace_words(TC_RSA_OPERATION_KEYGEN, bits) && state->workspace.words &&
      state->workspace.capacity >= TC_RSA_KEYGEN_WORKSPACE_WORDS(bits))
    TC_secure_zero(state->workspace.words,
                   TC_RSA_KEYGEN_WORKSPACE_WORDS(bits) * sizeof *state->workspace.words);
  TC_secure_zero(state, sizeof *state);
}

static TC_RSA_result tc_rsa_keygen_stop(TC_RSA_keygen_state* state, TC_RSA_result result)
{
  TC_RSA_keygen_clear(state);
  return result;
}

static TC_RSA_result tc_rsa_keygen_random(TC_RSA_keygen_state* state, TC_random_source random,
                                          uint8_t* output, size_t length)
{
  if (state->random_requests == state->random_limit)
    return TC_RSA_LIMIT;
  ++state->random_requests;
  return random.fill(random.context, output, length) == TC_OK ? TC_RSA_OK : TC_RSA_ERROR;
}

/* The first modulus-width region holds the encoded candidates between
 * steps. Arithmetic scratch after it can be cleared independently. */
typedef struct {
  uint8_t* p;
  uint8_t* q;
  TC_RSA_word* scratch;
  size_t prime_length;
  size_t prime_words;
} tc_rsa_keygen_layout;

static void tc_rsa_keygen_restart(TC_RSA_keygen_state* state, const tc_rsa_keygen_layout* layout,
                                  uint16_t phase)
{
  state->phase = phase;
  state->rounds = 0;
  const size_t words = TC_RSA_KEYGEN_WORKSPACE_WORDS(layout->prime_length * 16);
  TC_secure_zero(layout->scratch, (words - 2 * layout->prime_words) * sizeof *layout->scratch);
}

static TC_RSA_result tc_rsa_keygen_candidate(TC_RSA_keygen_state* state, TC_random_source random,
                                             const tc_rsa_keygen_layout* layout)
{
  const size_t length = layout->prime_length;
  uint8_t* candidate = state->phase == TC_RSA_KEYGEN_P_NEW ? layout->p : layout->q;
  ++state->candidates;
  TC_RSA_result status = tc_rsa_keygen_random(state, random, candidate, length);
  if (status != TC_RSA_OK)
    return status;
  candidate[0] |= 0xc0u;
  candidate[length - 1] |= 1u;
  /* A rejected candidate leaves the phase unchanged for the next draw. */
  if (!tc_rsa_keygen_candidate_filter(candidate, length))
    return TC_RSA_OK;
  if (state->phase == TC_RSA_KEYGEN_Q_NEW) {
    const size_t h = layout->prime_words;
    TC_RSA_word* scratch = layout->scratch;
    tc_mp_from_be(scratch, layout->p, length);
    tc_mp_from_be(scratch + h, layout->q, length);
    const int far_apart = tc_rsa_factors_far_apart(scratch, scratch + h, h, scratch + 2 * h);
    TC_secure_zero(scratch, 5 * h * sizeof *scratch);
    if (!far_apart)
      return TC_RSA_OK;
  }
  state->phase =
      state->phase == TC_RSA_KEYGEN_P_NEW ? TC_RSA_KEYGEN_P_PREPARE : TC_RSA_KEYGEN_Q_PREPARE;
  return TC_RSA_OK;
}

static void tc_rsa_keygen_prepare(TC_RSA_keygen_state* state, const tc_rsa_keygen_layout* layout)
{
  const int first = state->phase == TC_RSA_KEYGEN_P_PREPARE;
  const size_t h = layout->prime_words;
  TC_RSA_word* scratch = layout->scratch;
  tc_mp_from_be(scratch, first ? layout->p : layout->q, layout->prime_length);
  state->twos = (uint16_t)tc_mp_miller_rabin_prepare(scratch, h, scratch + 2 * h);
  state->rounds = 0;
  state->phase = first ? TC_RSA_KEYGEN_P_ROUND : TC_RSA_KEYGEN_Q_ROUND;
}

static TC_RSA_result tc_rsa_keygen_round(TC_RSA_keygen_state* state, TC_random_source random,
                                         const tc_rsa_keygen_layout* layout)
{
  const size_t h = layout->prime_words;
  TC_RSA_word* scratch = layout->scratch;
  TC_RSA_word* base = scratch + h;
  uint8_t* temporary = (uint8_t*)(scratch + 8 * h);
  TC_RSA_result status = tc_rsa_keygen_random(state, random, temporary, layout->prime_length);
  if (status != TC_RSA_OK)
    return status;
  const int first = state->phase == TC_RSA_KEYGEN_P_ROUND;
  const TC_bytes candidate = {first ? layout->p : layout->q, layout->prime_length};
  if (!tc_rsa_witness_sample(base, temporary, candidate, layout->prime_length, scratch, h,
                             scratch + 7 * h))
    return TC_RSA_OK;
  if (!tc_mp_miller_rabin_round(scratch, base, h, state->twos, scratch + 2 * h)) {
    tc_rsa_keygen_restart(state, layout, first ? TC_RSA_KEYGEN_P_NEW : TC_RSA_KEYGEN_Q_NEW);
  } else if (++state->rounds == TC_RSA_VALIDATION_ROUNDS) {
    if (first)
      tc_rsa_keygen_restart(state, layout, TC_RSA_KEYGEN_Q_NEW);
    else
      state->phase = TC_RSA_KEYGEN_DERIVE;
  }
  return TC_RSA_OK;
}

static int tc_rsa_keygen_publish(TC_RSA_keygen_state* state, const tc_rsa_keygen_layout* layout)
{
  TC_RSA_word *modulus_words, *d_words;
  const size_t length = layout->prime_length;
  if (!tc_rsa_keygen_derive(layout->p, layout->q, length, layout->scratch, &modulus_words,
                            &d_words)) {
    /* FIPS 186-5 A.1.1 3: d <= 2^(nlen/2) requires new primes. */
    tc_rsa_keygen_restart(state, layout, TC_RSA_KEYGEN_P_NEW);
    return 0;
  }
  tc_mp_to_be(state->output.modulus.data, modulus_words, 2 * length);
  state->output.exponent.data[0] = 1;
  state->output.exponent.data[1] = 0;
  state->output.exponent.data[2] = 1;
  tc_mp_to_be(state->output.d.data, d_words, 2 * length);
  memcpy(state->output.p.data, layout->p, length);
  memcpy(state->output.q.data, layout->q, length);
  return 1;
}

static TC_RSA_result tc_rsa_keygen_step(TC_RSA_keygen_state* state, TC_random_source random,
                                        TC_RSA_cancel_fn cancel, void* cancel_context,
                                        uint32_t* work)
{
  if (!state || !random.fill || state->marker != TC_RSA_KEYGEN_MARKER)
    return TC_RSA_ARGUMENT;
  const size_t bits = tc_rsa_keygen_bits(state);
  if (!TC_RSA_workspace_words(TC_RSA_OPERATION_KEYGEN, bits))
    return TC_RSA_ARGUMENT;
  if (state->phase < TC_RSA_KEYGEN_P_NEW || state->phase > TC_RSA_KEYGEN_DERIVE ||
      !state->workspace.words || state->workspace.capacity < TC_RSA_KEYGEN_WORKSPACE_WORDS(bits))
    return tc_rsa_keygen_stop(state, TC_RSA_ARGUMENT);
  const size_t prime_length = bits / 16;
  const size_t h = prime_length / sizeof(TC_RSA_word);
  uint8_t* p = (uint8_t*)state->workspace.words;
  const tc_rsa_keygen_layout layout = {p, p + prime_length, state->workspace.words + 2 * h,
                                       prime_length, h};
  const uint32_t candidate_work = (uint32_t)prime_length + 54;
  const uint32_t setup_work = UINT32_C(24) * (uint32_t)prime_length + 3;
  const uint32_t round_work = UINT32_C(24) * (uint32_t)prime_length + 2;

  /* Check cancellation once per draw or round. An accepted draw can advance
   * directly through preparation and its first round in the same iteration. */
  for (;;) {
    if (cancel && cancel(cancel_context))
      return tc_rsa_keygen_stop(state, TC_RSA_CANCELLED);
    if (state->phase == TC_RSA_KEYGEN_P_NEW || state->phase == TC_RSA_KEYGEN_Q_NEW) {
      if (state->candidates == state->candidate_limit)
        return tc_rsa_keygen_stop(state, TC_RSA_LIMIT);
      if (*work < candidate_work)
        return TC_RSA_IN_PROGRESS;
      *work -= candidate_work;
      TC_RSA_result status = tc_rsa_keygen_candidate(state, random, &layout);
      if (status != TC_RSA_OK)
        return tc_rsa_keygen_stop(state, status);
    }
    if (state->phase == TC_RSA_KEYGEN_P_PREPARE || state->phase == TC_RSA_KEYGEN_Q_PREPARE) {
      if (*work < setup_work)
        return TC_RSA_IN_PROGRESS;
      *work -= setup_work;
      tc_rsa_keygen_prepare(state, &layout);
    }
    if (state->phase == TC_RSA_KEYGEN_P_ROUND || state->phase == TC_RSA_KEYGEN_Q_ROUND) {
      if (*work < round_work)
        return TC_RSA_IN_PROGRESS;
      *work -= round_work;
      TC_RSA_result status = tc_rsa_keygen_round(state, random, &layout);
      if (status != TC_RSA_OK)
        return tc_rsa_keygen_stop(state, status);
    }
    if (state->phase == TC_RSA_KEYGEN_DERIVE) {
      if (*work < setup_work)
        return TC_RSA_IN_PROGRESS;
      *work -= setup_work;
      if (tc_rsa_keygen_publish(state, &layout))
        return tc_rsa_keygen_stop(state, TC_RSA_OK);
    }
  }
}

TC_RSA_result TC_RSA_keygen_step(TC_RSA_keygen_state* state, TC_random_source random,
                                 TC_RSA_cancel_fn cancel, void* cancel_context,
                                 TC_work_budget* work)
{
  if (!work)
    return TC_RSA_ARGUMENT;
  uint32_t available = work->remaining;
  TC_RSA_result result = tc_rsa_keygen_step(state, random, cancel, cancel_context, &available);
  work->remaining = available;
  return result;
}
#endif
