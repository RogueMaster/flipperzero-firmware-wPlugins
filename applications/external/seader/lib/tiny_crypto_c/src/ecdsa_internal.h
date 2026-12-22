/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_ECDSA_INTERNAL_H_
#define TC_ECDSA_INTERNAL_H_

/* Order arithmetic, verification and the signing path shared by both nonce sources. */
#if EC_ORDER_MASK
/* Order arithmetic uses a different Montgomery factor than field arithmetic. */
static void order_mul(ec_state* s, word* out, const word* a, const word* b)
{
  const tc_mp_modulus field = {EC_FIELD(s, EC_N), s->words, s->order_factor, s->w->product,
                               s->w->reduced};
  tc_mp_montgomery(out, a, b, &field);
}

/* FIPS 186-5 6.4.1 step 2 and 6.4.2 step 3: keep the leftmost len(n) bits of
 * the digest, then reduce the integer modulo n for the order arithmetic. */
static void digest_scalar(ec_state* s, word* out, const uint8_t* digest, size_t digest_len)
{
  if (digest_len > s->bytes)
    digest_len = s->bytes;
  tc_mp_from_be_padded(out, digest, digest_len, s->storage_bytes);
#if EC_ORDER_MASK & TC_EC_CURVE_P521_BIT
  if (s->bits == P521_BITS && digest_len == P521_BYTES)
    for (unsigned bit = P521_BITS; bit < P521_BYTES * 8; ++bit)
      tc_mp_shift_right(out, s->words, 0);
#endif
  tc_mp_reduce(out, out, 0, EC_FIELD(s, EC_N), s->words, s->w->reduced);
}

#endif

#if EC_VERIFY_MASK
static int verification_scalars(ec_state* s, const uint8_t* digest, size_t digest_len,
                                const uint8_t* signature, TC_ECDSA_workspace* workspace)
{
  import_value(s, EC_FIELD(s, 6), signature);
  import_value(s, EC_FIELD(s, 7), signature + s->bytes);
  if (tc_mp_zero_mask(EC_FIELD(s, 6), s->words) || tc_mp_zero_mask(EC_FIELD(s, 7), s->words) ||
      !tc_mp_subtract(s->w->reduced, EC_FIELD(s, 6), EC_FIELD(s, EC_N), s->words) ||
      !tc_mp_subtract(s->w->reduced, EC_FIELD(s, 7), EC_FIELD(s, EC_N), s->words))
    return 0;

  digest_scalar(s, EC_FIELD(s, 8), digest, digest_len);
  copy(s, EC_FIELD(s, 0), EC_FIELD(s, EC_SCALAR));
  memset(EC_FIELD(s, 1), 0, s->storage_bytes);
  EC_FIELD(s, 1)[0] = 1;
  order_mul(s, EC_FIELD(s, 2), EC_FIELD(s, 1), EC_FIELD(s, 0));
  order_mul(s, EC_FIELD(s, 7), EC_FIELD(s, 7), EC_FIELD(s, 0));
  invert_prime(s, EC_FIELD(s, 9), EC_FIELD(s, 7), EC_FIELD(s, 2), EC_FIELD(s, EC_N),
               s->order_factor);
  order_mul(s, EC_FIELD(s, 8), EC_FIELD(s, 8), EC_FIELD(s, 0));
  order_mul(s, EC_FIELD(s, 6), EC_FIELD(s, 6), EC_FIELD(s, 0));
  order_mul(s, EC_FIELD(s, 8), EC_FIELD(s, 8), EC_FIELD(s, 9));
  order_mul(s, EC_FIELD(s, 6), EC_FIELD(s, 6), EC_FIELD(s, 9));
  order_mul(s, workspace->scalars[0], EC_FIELD(s, 8), EC_FIELD(s, 1));
  order_mul(s, workspace->scalars[1], EC_FIELD(s, 6), EC_FIELD(s, 1));
  return 1;
}

/* ECDSA verification (SEC 1 4.1.4) on validated arguments. The workspace is
 * wiped. */
static TC_EC_result verify(TC_EC_curve curve, size_t bytes, const uint8_t* public_key,
                           const uint8_t* digest, size_t digest_len, const uint8_t* signature,
                           TC_ECDSA_workspace* workspace)
{
  ec_state s;
  unsigned i;
  TC_EC_result status = TC_EC_INVALID;
  initialize(&s, &workspace->ec, curve);
  if (public_key[0] != 4 || !verification_scalars(&s, digest, digest_len, signature, workspace))
    goto done;

  initialize(&s, &workspace->ec, curve);
  if (!import_affine(&s, public_key, bytes))
    goto done;
#if TC_EC_VERIFY_MODE == TC_EC_VERIFY_MODE_SHAMIR
  for (i = 0; i < 3; ++i)
    copy(&s, workspace->point[i], EC_FIELD(&s, 3 + i));
  initialize(&s, &workspace->ec, curve);
  prepare_generator(&s);
  for (i = 0; i < 3; ++i)
    copy(&s, EC_FIELD(&s, i), workspace->point[i]);
  point_add(&s, 1);
  for (i = 0; i < 3; ++i)
    copy(&s, EC_FIELD(&s, EC_SUM + i), EC_FIELD(&s, 6 + i));
  multiply_points_public(&s, workspace);
#else
  copy(&s, EC_FIELD(&s, EC_SCALAR), workspace->scalars[1]);
  multiply_point_public(&s);
  for (i = 0; i < 3; ++i)
    copy(&s, workspace->point[i], EC_FIELD(&s, i));

  initialize(&s, &workspace->ec, curve);
  prepare_generator(&s);
  copy(&s, EC_FIELD(&s, EC_SCALAR), workspace->scalars[0]);
  multiply_point_public(&s);
  for (i = 0; i < 3; ++i)
    copy(&s, EC_FIELD(&s, 3 + i), workspace->point[i]);
  point_add(&s, 1);
  for (i = 0; i < 3; ++i)
    copy(&s, EC_FIELD(&s, i), EC_FIELD(&s, 6 + i));
#endif
  if (tc_mp_zero_mask(EC_FIELD(&s, 2), s.words))
    goto done;
  point_to_affine(&s);
  memset(EC_FIELD(&s, 3), 0, s.storage_bytes);
  EC_FIELD(&s, 3)[0] = 1;
  mul(&s, EC_FIELD(&s, 0), EC_FIELD(&s, 0), EC_FIELD(&s, 3));
  tc_mp_reduce(EC_FIELD(&s, 0), EC_FIELD(&s, 0), 0, EC_FIELD(&s, EC_N), s.words, s.w->reduced);
  import_value(&s, EC_FIELD(&s, 1), signature);
  if (tc_mp_equal(EC_FIELD(&s, 0), EC_FIELD(&s, 1), s.words))
    status = TC_EC_OK;
done:
  TC_secure_zero(workspace, sizeof *workspace);
  return status;
}

#endif

#if TC_EC_SIGN_MASK
/* Storage rules shared by both signing entry points: every span present,
 * and the inputs, signature, workspace and caller control/work state disjoint. */
static int sign_storage_valid(TC_bytes private_key, TC_bytes public_key, TC_bytes digest,
                              TC_buffer signature, const TC_ECDSA_workspace* workspace,
                              TC_bytes extra_write, TC_bytes extra_input)
{
  const TC_bytes spans[] = {private_key,
                            digest,
                            {signature.data, signature.capacity},
                            {(const uint8_t*)workspace, sizeof *workspace},
                            extra_write};
  const TC_bytes inputs[] = {public_key, extra_input};
  return workspace && private_key.data && public_key.data && digest.data && digest.length &&
         signature.data && tc_internal_writes_disjoint(spans, 5, inputs, 2);
}

/* Size, key length and first-attempt budget checks shared by both signing
 * entry points. They run before any workspace write, so a rejected call
 * leaves the caller's storage unchanged. */
static TC_EC_result sign_preflight(TC_EC_curve curve, size_t bytes, TC_bytes private_key,
                                   TC_bytes public_key, TC_buffer signature, size_t attempts,
                                   uint32_t work_remaining)
{
  /* Reject unsupported sizes before using fixed-size temporary buffers. */
  if (!bytes || bytes > TC_EC_MAX_BYTES)
    return TC_EC_UNSUPPORTED;
  if (private_key.length != bytes || public_key.length != 1 + 2 * bytes)
    return TC_EC_INVALID;
  if (signature.capacity < 2 * bytes || !attempts ||
      work_remaining < TC_EC_operation_work(curve, TC_EC_OPERATION_SIGN))
    return TC_EC_LIMIT;
  return TC_EC_OK;
}

static TC_EC_result sign_with_entropy(TC_EC_curve curve, unsigned mask, TC_bytes private_key,
                                      TC_bytes public_key, TC_bytes digest, TC_buffer signature,
                                      TC_ECDSA_workspace* workspace, TC_EC_execution* execution)
{
  ec_state s;
  const size_t bytes = operation_bytes(curve, mask);
  uint8_t nonce[TC_EC_MAX_BYTES];
  uint8_t candidate[2 * TC_EC_MAX_BYTES];
  if (!execution || !execution->random.fill ||
      !sign_storage_valid(private_key, public_key, digest, signature, workspace,
                          (TC_bytes){(const uint8_t*)execution, sizeof *execution},
                          (TC_bytes){NULL, 0}))
    return TC_EC_ARGUMENT;
  TC_EC_result status = sign_preflight(curve, bytes, private_key, public_key, signature,
                                       execution->random_attempts, execution->work.remaining);
  if (status != TC_EC_OK)
    return status;
  status = TC_EC_LIMIT;
  initialize(&s, &workspace->ec, curve);
  import_value(&s, workspace->scalars[0], private_key.data);
  int private_key_is_valid = scalar_valid(&s, workspace->scalars[0]);
  TC_TEST_DECLASSIFY(private_key_is_valid);
  if (!private_key_is_valid) {
    status = TC_EC_INVALID;
    goto done;
  }
  digest_scalar(&s, workspace->scalars[1], digest.data, digest.length);

  for (size_t attempt = 0; attempt < execution->random_attempts; ++attempt) {
    status = charge(curve, TC_EC_OPERATION_SIGN, &execution->work);
    if (status != TC_EC_OK)
      goto done;
    status = TC_EC_LIMIT;
    initialize(&s, &workspace->ec, curve);
    if (execution->random.fill(execution->random.context, nonce, bytes) != TC_OK) {
      status = TC_EC_ERROR;
      goto done;
    }
#if TC_EC_SIGN_MASK & TC_EC_CURVE_P521_BIT
    mask_random_scalar(curve, nonce);
#endif
    import_value(&s, EC_FIELD(&s, EC_SCALAR), nonce);
    /* The work budget reports the number of attempts. Keep the candidate
     * private while allowing the harness to observe retry and fault verdicts. */
    int candidate_is_valid = scalar_valid(&s, EC_FIELD(&s, EC_SCALAR));
    TC_TEST_DECLASSIFY(candidate_is_valid);
    if (!candidate_is_valid)
      continue;
    copy(&s, workspace->point[2], EC_FIELD(&s, EC_SCALAR));
    prepare_generator(&s);
    multiply_point(&s);
    word point_at_infinity = tc_mp_zero_mask(EC_FIELD(&s, 2), s.words);
    TC_TEST_DECLASSIFY(point_at_infinity);
    if (point_at_infinity)
      continue;
    point_to_affine(&s);
    memset(EC_FIELD(&s, 3), 0, s.storage_bytes);
    EC_FIELD(&s, 3)[0] = 1;
    mul(&s, EC_FIELD(&s, 0), EC_FIELD(&s, 0), EC_FIELD(&s, 3));
    tc_mp_reduce(workspace->point[0], EC_FIELD(&s, 0), 0, EC_FIELD(&s, EC_N), s.words,
                 s.w->reduced);
    word r_is_zero = tc_mp_zero_mask(workspace->point[0], s.words);
    TC_TEST_DECLASSIFY(r_is_zero);
    if (r_is_zero)
      continue;

    initialize(&s, &workspace->ec, curve);
    copy(&s, EC_FIELD(&s, 0), EC_FIELD(&s, EC_SCALAR));
    memset(EC_FIELD(&s, 1), 0, s.storage_bytes);
    EC_FIELD(&s, 1)[0] = 1;
    order_mul(&s, EC_FIELD(&s, 2), EC_FIELD(&s, 1), EC_FIELD(&s, 0));
    order_mul(&s, EC_FIELD(&s, 3), workspace->point[0], EC_FIELD(&s, 0));
    order_mul(&s, EC_FIELD(&s, 4), workspace->scalars[0], EC_FIELD(&s, 0));
    order_mul(&s, EC_FIELD(&s, 5), EC_FIELD(&s, 3), EC_FIELD(&s, 4));
    order_mul(&s, EC_FIELD(&s, 6), workspace->scalars[1], EC_FIELD(&s, 0));
    tc_mp_add_mod(EC_FIELD(&s, 7), EC_FIELD(&s, 5), EC_FIELD(&s, 6), EC_FIELD(&s, EC_N), s.words,
                  s.w->reduced);
    order_mul(&s, EC_FIELD(&s, 8), workspace->point[2], EC_FIELD(&s, 0));
    invert_prime(&s, EC_FIELD(&s, 9), EC_FIELD(&s, 8), EC_FIELD(&s, 2), EC_FIELD(&s, EC_N),
                 s.order_factor);
    order_mul(&s, EC_FIELD(&s, 10), EC_FIELD(&s, 7), EC_FIELD(&s, 9));
    order_mul(&s, EC_FIELD(&s, 11), EC_FIELD(&s, 10), EC_FIELD(&s, 1));
    word s_is_zero = tc_mp_zero_mask(EC_FIELD(&s, 11), s.words);
    TC_TEST_DECLASSIFY(s_is_zero);
    if (s_is_zero)
      continue;
    tc_mp_to_be(candidate, workspace->point[0], bytes);
    tc_mp_to_be(candidate + bytes, EC_FIELD(&s, 11), bytes);
#if defined(TC_TEST_ECDSA_FAULT)
    if (tc_test_ecdsa_fault)
      tc_test_ecdsa_fault(candidate, 2 * bytes);
#endif
#if TC_ECDSA_SIGN_VERIFY
    /* Verification may use public-data arithmetic on the signature. */
    TC_TEST_DECLASSIFY(candidate);
    /* Release only a signature that verifies under the caller's public key. */
    if (verify(curve, bytes, public_key.data, digest.data, digest.length, candidate, workspace) !=
        TC_EC_OK) {
      status = TC_EC_ERROR;
      goto done;
    }
#endif
    memcpy(signature.data, candidate, 2 * bytes);
    status = TC_EC_OK;
    break;
  }
done:
  TC_secure_zero(nonce, sizeof nonce);
  TC_secure_zero(candidate, sizeof candidate);
  TC_secure_zero(workspace, sizeof *workspace);
  return status;
}
#endif

#endif /* TC_ECDSA_INTERNAL_H_ */
