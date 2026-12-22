/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_EC_POINT_INTERNAL_H_
#define TC_EC_POINT_INTERNAL_H_

/* Field and point arithmetic share the caller-provided EC workspace. */
typedef TC_EC_word word;
typedef struct {
  TC_EC_workspace* w;
  size_t words, bytes, storage_bytes, bits;
#if TC_EC_GENERAL_A_SLOTS
  int a_minus_3;
#endif
#if EC_ORDER_MASK
  word order_factor;
#endif
#if TC_EC_WORD_BITS == 64 || TC_EC_GENERAL_A_SLOTS
  word field_factor;
#endif
#if EC_VERIFY_MASK && TC_EC_VERIFY_MODE == TC_EC_VERIFY_MODE_SHAMIR
  const uint8_t* parameters;
#endif
} ec_state;

/* Workspace fields: four Jacobian points in slots 0..11, eight temporaries
 * in slots 12..19, then the curve constants and the scalar. */
enum {
  EC_P = 20,
  EC_N,
  EC_B,
  EC_R2,
  EC_ONE,
  EC_SCALAR,
#if TC_EC_GENERAL_A_SLOTS
  EC_A,
#endif
  EC_SUM
};
#if TC_EC_VERIFY_MODE == TC_EC_VERIFY_MODE_SHAMIR
#define EC_SLOTS_USED (EC_SUM + 3)
#else
#define EC_SLOTS_USED (EC_SCALAR + 1 + TC_EC_GENERAL_A_SLOTS)
#endif
/* The workspace holds exactly the slots this file indexes. */
typedef char ec_field_slots_match[TC_EC_FIELD_SLOTS == EC_SLOTS_USED ? 1 : -1];
#define EC_FIELD(s, i) ((s)->w->fields[(i)])
#define EC_TEMP(s, i) EC_FIELD(s, 12 + (i))

static void add(ec_state* s, word* out, const word* a, const word* b)
{
  tc_mp_add_mod(out, a, b, EC_FIELD(s, EC_P), s->words, s->w->reduced);
}

static void sub(ec_state* s, word* out, const word* a, const word* b)
{
  tc_mp_sub_mod(out, a, b, EC_FIELD(s, EC_P), s->words);
}

/* Montgomery multiplication. The factor depends on the selected prime and
 * limb width. Carry propagation has a fixed loop bound. */
static word field_factor(const ec_state* s)
{
#if TC_EC_WORD_BITS == 64 || TC_EC_GENERAL_A_SLOTS
  return s->field_factor;
#else
  /* The low limb of every supported NIST field prime is -1 at these widths. */
  (void)s;
  return 1;
#endif
}

static void mul(ec_state* s, word* out, const word* a, const word* b)
{
  const tc_mp_modulus field = {EC_FIELD(s, EC_P), s->words, field_factor(s), s->w->product,
                               s->w->reduced};
  tc_mp_montgomery(out, a, b, &field);
}

static void copy(ec_state* s, word* out, const word* in)
{
  if (out != in)
    memcpy(out, in, s->storage_bytes);
}

static int curve_a_minus_3(const ec_state* s)
{
#if TC_EC_GENERAL_A_SLOTS
  return s->a_minus_3;
#else
  (void)s;
  return 1;
#endif
}

/* Jacobian coordinates: affine x = X/Z^2, y = Y/Z^3. Z = 0 is infinity.
 * a = -3 lets the doubling slope use 3(X-Z^2)(X+Z^2). */
#if EC_MULTIPLY_MASK
static void point_double(ec_state* s, unsigned out, unsigned in)
{
  word *x = EC_FIELD(s, in), *y = EC_FIELD(s, in + 1), *z = EC_FIELD(s, in + 2);
  mul(s, EC_TEMP(s, 0), x, x);
  mul(s, EC_TEMP(s, 1), y, y);
  mul(s, EC_TEMP(s, 2), EC_TEMP(s, 1), EC_TEMP(s, 1));
  add(s, EC_TEMP(s, 3), x, EC_TEMP(s, 1));
  mul(s, EC_TEMP(s, 3), EC_TEMP(s, 3), EC_TEMP(s, 3));
  sub(s, EC_TEMP(s, 3), EC_TEMP(s, 3), EC_TEMP(s, 0));
  sub(s, EC_TEMP(s, 3), EC_TEMP(s, 3), EC_TEMP(s, 2));
  add(s, EC_TEMP(s, 3), EC_TEMP(s, 3), EC_TEMP(s, 3));
  mul(s, EC_TEMP(s, 4), z, z);
  if (curve_a_minus_3(s)) {
    sub(s, EC_TEMP(s, 5), x, EC_TEMP(s, 4));
    add(s, EC_TEMP(s, 4), x, EC_TEMP(s, 4));
    mul(s, EC_TEMP(s, 5), EC_TEMP(s, 5), EC_TEMP(s, 4));
    add(s, EC_TEMP(s, 4), EC_TEMP(s, 5), EC_TEMP(s, 5));
    add(s, EC_TEMP(s, 4), EC_TEMP(s, 4), EC_TEMP(s, 5));
  } else {
#if TC_EC_GENERAL_A_SLOTS
    mul(s, EC_TEMP(s, 5), EC_TEMP(s, 4), EC_TEMP(s, 4));
    mul(s, EC_TEMP(s, 5), EC_TEMP(s, 5), EC_FIELD(s, EC_A));
    add(s, EC_TEMP(s, 4), EC_TEMP(s, 0), EC_TEMP(s, 0));
    add(s, EC_TEMP(s, 4), EC_TEMP(s, 4), EC_TEMP(s, 0));
    add(s, EC_TEMP(s, 4), EC_TEMP(s, 5), EC_TEMP(s, 4));
#endif
  }
  mul(s, EC_FIELD(s, out), EC_TEMP(s, 4), EC_TEMP(s, 4));
  sub(s, EC_FIELD(s, out), EC_FIELD(s, out), EC_TEMP(s, 3));
  sub(s, EC_FIELD(s, out), EC_FIELD(s, out), EC_TEMP(s, 3));
  sub(s, EC_TEMP(s, 3), EC_TEMP(s, 3), EC_FIELD(s, out));
  mul(s, EC_FIELD(s, out + 1), EC_TEMP(s, 4), EC_TEMP(s, 3));
  add(s, EC_TEMP(s, 2), EC_TEMP(s, 2), EC_TEMP(s, 2));
  add(s, EC_TEMP(s, 2), EC_TEMP(s, 2), EC_TEMP(s, 2));
  add(s, EC_TEMP(s, 2), EC_TEMP(s, 2), EC_TEMP(s, 2));
  sub(s, EC_FIELD(s, out + 1), EC_FIELD(s, out + 1), EC_TEMP(s, 2));
  mul(s, EC_FIELD(s, out + 2), y, z);
  add(s, EC_FIELD(s, out + 2), EC_FIELD(s, out + 2), EC_FIELD(s, out + 2));
}

/* Compute R0 + R1 in slots 6..8. Secret-scalar callers precompute doubling
 * in slots 9..11. Public-scalar callers compute it only for equal points. */
static void point_add(ec_state* s, int public_inputs)
{
  word equal, first_infinity, second_infinity;
  unsigned i;
  mul(s, EC_TEMP(s, 0), EC_FIELD(s, 2), EC_FIELD(s, 2));
  mul(s, EC_TEMP(s, 1), EC_FIELD(s, 5), EC_FIELD(s, 5));
  mul(s, EC_TEMP(s, 2), EC_FIELD(s, 0), EC_TEMP(s, 1));
  mul(s, EC_TEMP(s, 3), EC_FIELD(s, 3), EC_TEMP(s, 0));
  mul(s, EC_TEMP(s, 1), EC_TEMP(s, 1), EC_FIELD(s, 5));
  mul(s, EC_TEMP(s, 0), EC_TEMP(s, 0), EC_FIELD(s, 2));
  mul(s, EC_TEMP(s, 4), EC_FIELD(s, 1), EC_TEMP(s, 1));
  mul(s, EC_TEMP(s, 5), EC_FIELD(s, 4), EC_TEMP(s, 0));
  sub(s, EC_TEMP(s, 3), EC_TEMP(s, 3), EC_TEMP(s, 2));
  sub(s, EC_TEMP(s, 5), EC_TEMP(s, 5), EC_TEMP(s, 4));
  equal =
      (word)(tc_mp_zero_mask(EC_TEMP(s, 3), s->words) & tc_mp_zero_mask(EC_TEMP(s, 5), s->words));
  first_infinity = tc_mp_zero_mask(EC_FIELD(s, 2), s->words);
  second_infinity = tc_mp_zero_mask(EC_FIELD(s, 5), s->words);
  mul(s, EC_TEMP(s, 6), EC_TEMP(s, 3), EC_TEMP(s, 3));
  mul(s, EC_TEMP(s, 7), EC_TEMP(s, 6), EC_TEMP(s, 3));
  mul(s, EC_TEMP(s, 2), EC_TEMP(s, 2), EC_TEMP(s, 6));
  mul(s, EC_FIELD(s, 6), EC_TEMP(s, 5), EC_TEMP(s, 5));
  sub(s, EC_FIELD(s, 6), EC_FIELD(s, 6), EC_TEMP(s, 7));
  sub(s, EC_FIELD(s, 6), EC_FIELD(s, 6), EC_TEMP(s, 2));
  sub(s, EC_FIELD(s, 6), EC_FIELD(s, 6), EC_TEMP(s, 2));
  sub(s, EC_TEMP(s, 2), EC_TEMP(s, 2), EC_FIELD(s, 6));
  mul(s, EC_FIELD(s, 7), EC_TEMP(s, 5), EC_TEMP(s, 2));
  mul(s, EC_TEMP(s, 4), EC_TEMP(s, 4), EC_TEMP(s, 7));
  sub(s, EC_FIELD(s, 7), EC_FIELD(s, 7), EC_TEMP(s, 4));
  mul(s, EC_FIELD(s, 8), EC_FIELD(s, 2), EC_FIELD(s, 5));
  mul(s, EC_FIELD(s, 8), EC_FIELD(s, 8), EC_TEMP(s, 3));
  if (public_inputs && equal)
    point_double(s, 9, 0);
  for (i = 0; i < 3; ++i) {
    tc_mp_select(EC_FIELD(s, 6 + i), EC_FIELD(s, 9 + i), EC_FIELD(s, 6 + i), equal, s->words);
    tc_mp_select(EC_FIELD(s, 6 + i), EC_FIELD(s, 3 + i), EC_FIELD(s, 6 + i), first_infinity,
                 s->words);
    tc_mp_select(EC_FIELD(s, 6 + i), EC_FIELD(s, i), EC_FIELD(s, 6 + i), second_infinity, s->words);
  }
}

/* Constant-time swap of the ladder points (fields 0-2 and 3-5) when bit is 1. */
#if EC_SECRET_MASK
static void swap_points(ec_state* s, unsigned bit)
{
  const word mask = tc_mp_mask(bit);
  for (unsigned coordinate = 0; coordinate < 3; ++coordinate)
    tc_mp_swap(EC_FIELD(s, coordinate), EC_FIELD(s, 3 + coordinate), mask, s->words);
}

static void multiply_point(ec_state* s)
{
  size_t i;
  unsigned coordinate;
  for (i = s->bits; i > 0; --i) {
    unsigned bit = (unsigned)((EC_FIELD(s, EC_SCALAR)[(i - 1) / TC_EC_WORD_BITS] >>
                               ((i - 1) % TC_EC_WORD_BITS)) &
                              1u);
    swap_points(s, bit);
    point_double(s, 9, 0);
    point_add(s, 0);
    for (coordinate = 0; coordinate < 3; ++coordinate) {
      copy(s, EC_FIELD(s, coordinate), EC_FIELD(s, 9 + coordinate));
      copy(s, EC_FIELD(s, 3 + coordinate), EC_FIELD(s, 6 + coordinate));
    }
    swap_points(s, bit);
  }
}

#endif

#if EC_VERIFY_MASK && TC_EC_VERIFY_MODE == TC_EC_VERIFY_MODE_SEQUENTIAL
/* Verification scalars are public. Skip point additions for zero bits while
 * retaining the same complete addition formulas for exceptional points. */
static void multiply_point_public(ec_state* s)
{
  for (unsigned coordinate = 0; coordinate < 3; ++coordinate)
    memset(EC_FIELD(s, coordinate), 0, s->storage_bytes);
  for (size_t i = s->bits; i > 0; --i) {
    const unsigned bit = (unsigned)((EC_FIELD(s, EC_SCALAR)[(i - 1) / TC_EC_WORD_BITS] >>
                                     ((i - 1) % TC_EC_WORD_BITS)) &
                                    1u);
    point_double(s, 9, 0);
    for (unsigned coordinate = 0; coordinate < 3; ++coordinate)
      copy(s, EC_FIELD(s, coordinate), EC_FIELD(s, 9 + coordinate));
    if (bit) {
      point_add(s, 1);
      for (unsigned coordinate = 0; coordinate < 3; ++coordinate)
        copy(s, EC_FIELD(s, coordinate), EC_FIELD(s, 6 + coordinate));
    }
  }
}
#endif

/* Fermat inversion over either curve prime. The exponent and loop shape are
 * public. The base may contain a secret nonce or point coordinate. */
static void invert_prime(ec_state* s, word* out, const word* base, const word* one,
                         const word* prime, word factor)
{
  copy(s, out, one);
  for (size_t i = s->bits; i > 0; --i) {
    const size_t index = (i - 1) / TC_EC_WORD_BITS;
    word exponent = prime[index];
    if (index == 0)
      exponent = (word)(exponent - 2u);
    const tc_mp_modulus field = {prime, s->words, factor, s->w->product, s->w->reduced};
    tc_mp_montgomery(out, out, out, &field);
    if ((exponent >> ((i - 1) % TC_EC_WORD_BITS)) & 1u)
      tc_mp_montgomery(out, out, base, &field);
  }
}

static void point_to_affine(ec_state* s)
{
  invert_prime(s, EC_FIELD(s, 3), EC_FIELD(s, 2), EC_FIELD(s, EC_ONE), EC_FIELD(s, EC_P),
               field_factor(s));
  mul(s, EC_FIELD(s, 4), EC_FIELD(s, 3), EC_FIELD(s, 3));
  mul(s, EC_FIELD(s, 0), EC_FIELD(s, 0), EC_FIELD(s, 4));
  mul(s, EC_FIELD(s, 4), EC_FIELD(s, 4), EC_FIELD(s, 3));
  mul(s, EC_FIELD(s, 1), EC_FIELD(s, 1), EC_FIELD(s, 4));
}

#endif

/* Load one big-endian curve parameter row, which may live in AVR flash.
 * Caller inputs in RAM use tc_mp_from_be. */
static void import_parameter(ec_state* s, word* out, const uint8_t* row)
{
#if TC_EC_WORD_BITS == 8
  const uint8_t* end = row + s->bytes;
  while (end != row) {
    --end;
    *out++ = EC_BYTE(end);
  }
#else
  memset(out, 0, s->storage_bytes);
  for (size_t i = 0; i < s->bytes; ++i)
    out[i / sizeof(word)] |=
        (word)((word)EC_BYTE(row + s->bytes - 1 - i) << (8 * (i % sizeof(word))));
#endif
}

static void import_value(ec_state* s, word* out, const uint8_t* bytes)
{
  tc_mp_from_be_padded(out, bytes, s->bytes, s->storage_bytes);
}

static void initialize(ec_state* s, TC_EC_workspace* workspace, TC_EC_curve curve)
{
  const ec_curve_info* info = curve_info(curve);
  const uint8_t* params = info->parameters;
  unsigned i;
  s->w = workspace;
  s->bytes = info->bytes;
  s->bits = info->bits;
  s->words = (info->bits + TC_EC_WORD_BITS - 1) / TC_EC_WORD_BITS;
  s->storage_bytes = s->words * sizeof(word);
#if TC_EC_GENERAL_A_SLOTS
  s->a_minus_3 = info->a_minus_3;
#endif
  memset(workspace, 0, sizeof *workspace);
#if EC_VERIFY_MASK && TC_EC_VERIFY_MODE == TC_EC_VERIFY_MODE_SHAMIR
  s->parameters = params;
#endif
  for (i = 0; i < 4; ++i)
    import_parameter(s, EC_FIELD(s, EC_P + i), params + i * s->bytes);
#if EC_ORDER_MASK
#if EC_ORDER_MASK != TC_EC_ENABLED_CURVES
  if (info->order_r2) {
#endif
    import_parameter(s, EC_FIELD(s, EC_SCALAR), info->order_r2);
    s->order_factor = tc_mp_montgomery_factor(EC_FIELD(s, EC_N)[0]);
#if EC_ORDER_MASK != TC_EC_ENABLED_CURVES
  }
#endif
#endif
#if TC_EC_WORD_BITS == 64 || TC_EC_GENERAL_A_SLOTS
  s->field_factor = tc_mp_montgomery_factor(EC_FIELD(s, EC_P)[0]);
#endif
  import_parameter(s, EC_FIELD(s, 3), params + 4 * s->bytes);
  import_parameter(s, EC_FIELD(s, 4), params + 5 * s->bytes);
  EC_FIELD(s, EC_ONE)[0] = 1;
  mul(s, EC_FIELD(s, EC_ONE), EC_FIELD(s, EC_ONE), EC_FIELD(s, EC_R2));
  mul(s, EC_FIELD(s, EC_B), EC_FIELD(s, EC_B), EC_FIELD(s, EC_R2));
#if TC_EC_GENERAL_A_SLOTS
  if (!s->a_minus_3)
    import_parameter(s, EC_FIELD(s, EC_A), params + 6 * s->bytes);
#endif
}

#if EC_POINT_CHECK_MASK
/* Load the affine coordinates into the second Jacobian point. */
static int import_affine(ec_state* s, const uint8_t* point, size_t bytes)
{
  import_value(s, EC_FIELD(s, 3), point + 1);
  import_value(s, EC_FIELD(s, 4), point + 1 + bytes);
#if TC_EC_POINT_MASK
  word in_range = tc_mp_subtract(s->w->reduced, EC_FIELD(s, 3), EC_FIELD(s, EC_P), s->words);
  in_range &= tc_mp_subtract(s->w->reduced, EC_FIELD(s, 4), EC_FIELD(s, EC_P), s->words);
  /* Coordinates can be secret. Keep out-of-range values out of Montgomery
   * arithmetic while completing the same operations on bounded operands. */
  const word mask = tc_mp_mask((unsigned)in_range);
  for (unsigned i = 3; i <= 4; ++i)
    tc_mp_select(EC_FIELD(s, i), EC_FIELD(s, i), EC_FIELD(s, EC_ONE), mask, s->words);
#else
  if (!tc_mp_subtract(s->w->reduced, EC_FIELD(s, 3), EC_FIELD(s, EC_P), s->words) ||
      !tc_mp_subtract(s->w->reduced, EC_FIELD(s, 4), EC_FIELD(s, EC_P), s->words))
    return 0;
  const word in_range = 1;
#endif
  mul(s, EC_FIELD(s, 3), EC_FIELD(s, 3), EC_FIELD(s, EC_R2));
  mul(s, EC_FIELD(s, 4), EC_FIELD(s, 4), EC_FIELD(s, EC_R2));
  copy(s, EC_FIELD(s, 5), EC_FIELD(s, EC_ONE));
  mul(s, EC_TEMP(s, 0), EC_FIELD(s, 4), EC_FIELD(s, 4));
  mul(s, EC_TEMP(s, 1), EC_FIELD(s, 3), EC_FIELD(s, 3));
  mul(s, EC_TEMP(s, 1), EC_TEMP(s, 1), EC_FIELD(s, 3));
  if (curve_a_minus_3(s)) {
    sub(s, EC_TEMP(s, 1), EC_TEMP(s, 1), EC_FIELD(s, 3));
    sub(s, EC_TEMP(s, 1), EC_TEMP(s, 1), EC_FIELD(s, 3));
    sub(s, EC_TEMP(s, 1), EC_TEMP(s, 1), EC_FIELD(s, 3));
  } else {
#if TC_EC_GENERAL_A_SLOTS
    mul(s, EC_TEMP(s, 2), EC_FIELD(s, EC_A), EC_FIELD(s, 3));
    add(s, EC_TEMP(s, 1), EC_TEMP(s, 1), EC_TEMP(s, 2));
#endif
  }
  add(s, EC_TEMP(s, 1), EC_TEMP(s, 1), EC_FIELD(s, EC_B));
  sub(s, EC_TEMP(s, 0), EC_TEMP(s, 0), EC_TEMP(s, 1));
  return (int)(in_range & tc_mp_zero_mask(EC_TEMP(s, 0), s->words));
}

#endif

#if EC_KEY_MASK || TC_EC_SIGN_MASK || EC_VERIFY_MASK
/* The built-in generator coordinates are already Montgomery residues. */
static void prepare_generator(ec_state* s)
{
  copy(s, EC_FIELD(s, 5), EC_FIELD(s, EC_ONE));
}
#endif

#if EC_VERIFY_MASK && TC_EC_VERIFY_MODE == TC_EC_VERIFY_MODE_SHAMIR
/* Load the generator into the addend slots again. */
static void import_generator(ec_state* s)
{
  import_parameter(s, EC_FIELD(s, 3), s->parameters + 4 * s->bytes);
  import_parameter(s, EC_FIELD(s, 4), s->parameters + 5 * s->bytes);
  prepare_generator(s);
}

/* u1*G + u2*Q with one doubling per bit. Both scalars are public, as in
 * multiply_point_public, so each bit pair selects the addend by branch: the
 * public key from the ECDSA workspace, the generator, or their precomputed
 * sum in the EC_SUM slots. */
static void multiply_points_public(ec_state* s, const TC_ECDSA_workspace* workspace)
{
  for (unsigned coordinate = 0; coordinate < 3; ++coordinate)
    memset(EC_FIELD(s, coordinate), 0, s->storage_bytes);
  for (size_t i = s->bits; i > 0; --i) {
    const size_t index = (i - 1) / TC_EC_WORD_BITS, shift = (i - 1) % TC_EC_WORD_BITS;
    const unsigned generator = (unsigned)((workspace->scalars[0][index] >> shift) & 1u);
    const unsigned point = (unsigned)((workspace->scalars[1][index] >> shift) & 1u);
    point_double(s, 9, 0);
    for (unsigned coordinate = 0; coordinate < 3; ++coordinate)
      copy(s, EC_FIELD(s, coordinate), EC_FIELD(s, 9 + coordinate));
    if (!(generator | point))
      continue;
    if (generator & point) {
      for (unsigned coordinate = 0; coordinate < 3; ++coordinate)
        copy(s, EC_FIELD(s, 3 + coordinate), EC_FIELD(s, EC_SUM + coordinate));
    } else if (point) {
      for (unsigned coordinate = 0; coordinate < 3; ++coordinate)
        copy(s, EC_FIELD(s, 3 + coordinate), workspace->point[coordinate]);
    } else {
      import_generator(s);
    }
    point_add(s, 1);
    for (unsigned coordinate = 0; coordinate < 3; ++coordinate)
      copy(s, EC_FIELD(s, coordinate), EC_FIELD(s, 6 + coordinate));
  }
}
#endif

/* Leave Montgomery form by multiplying by one, through the inversion
 * temporaries point_to_affine has finished with. */
#if EC_KEY_MASK || TC_EC_POINT_MASK
static void export_coordinate(ec_state* s, uint8_t* output, unsigned coordinate)
{
  memset(EC_FIELD(s, 3), 0, s->storage_bytes);
  EC_FIELD(s, 3)[0] = 1;
  mul(s, EC_FIELD(s, 4), EC_FIELD(s, coordinate), EC_FIELD(s, 3));
  tc_mp_to_be(output, EC_FIELD(s, 4), s->bytes);
}

static void export_point(ec_state* s, uint8_t* output)
{
  output[0] = 4;
  export_coordinate(s, output + 1, 0);
  export_coordinate(s, output + 1 + s->bytes, 1);
}
#endif

#endif /* TC_EC_POINT_INTERNAL_H_ */
