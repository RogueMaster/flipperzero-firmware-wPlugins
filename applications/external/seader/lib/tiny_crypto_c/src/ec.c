/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include "ec_internal.h"
#include "internal.h"
#if TC_ENABLE_EC
#include <tiny_crypto/hash.h>
#include "hash_core_internal.h"
#define TC_MP_WORD_BITS TC_EC_WORD_BITS
/* The EC limb width can differ from the RSA one, so this unit keeps its own
 * copies of the arithmetic. */
#define TC_MP_LOCAL 1
#include "mp_arith_internal.h"
#if defined(__AVR__) && TC_AVR_PROGMEM
#include <avr/pgmspace.h>
#define EC_STORAGE PROGMEM
#define EC_BYTE(p) pgm_read_byte(p)
#else
#define EC_STORAGE
#define EC_BYTE(p) (*(p))
#endif
#define EC_ORDER_MASK (TC_EC_VERIFY_MASK | TC_EC_SIGN_MASK)
#define EC_VERIFY_MASK (TC_EC_VERIFY_MASK | (TC_ECDSA_SIGN_VERIFY ? TC_EC_SIGN_MASK : 0))
#define EC_SECRET_MASK (EC_KEY_MASK | TC_EC_SIGN_MASK | TC_EC_POINT_MASK)
#define EC_KEY_MASK (TC_EC_PUBLIC_MASK | TC_EC_GENERATE_MASK | TC_EC_ECDH_MASK)
#define EC_MULTIPLY_MASK (EC_SECRET_MASK | EC_VERIFY_MASK)
#define EC_POINT_CHECK_MASK                                                                        \
  (TC_EC_VALIDATE_MASK | TC_EC_CVC_VALIDATE_MASK | TC_EC_ECDH_MASK | EC_VERIFY_MASK |              \
   TC_EC_POINT_MASK)

enum { EC_POINT_VALIDATION_WORK = 1, P521_BITS = 521, P521_BYTES = (P521_BITS + 7) / 8 };

/* One translation unit keeps the selected limb width and private arithmetic
 * local to EC, including builds that compile ec.c directly. */
#include "ec_curves_internal.h"
#include "ec_point_internal.h"

static size_t operation_bytes(TC_EC_curve curve, unsigned mask)
{
  const ec_curve_info* info = curve_info(curve);
  return info && (mask & info->bit) ? info->bytes : 0;
}

#if TC_SCP_ENABLE_11
size_t tc_ec_scp11_coordinate_bytes(TC_EC_curve curve)
{
  return operation_bytes(curve, TC_SCP11_CURVE_MASK);
}
#endif

#if TC_EC_PUBLIC_OPERATIONS
size_t TC_EC_coordinate_bytes(TC_EC_curve curve)
{
  const ec_curve_info* info = curve_info(curve);
  return info ? info->bytes : 0;
}

/* Work units per operation. A scalar multiplication or an inversion costs one
 * unit per curve bit. */
uint32_t TC_EC_operation_work(TC_EC_curve curve, TC_EC_operation operation)
{
  const ec_curve_info* info = curve_info(curve);
  if (!info)
    return 0;
  const uint32_t bits = (uint32_t)info->bits;
  const unsigned bit = info->bit;
  switch (operation) {
  case TC_EC_OPERATION_PUBLIC_KEY:
    return bit & TC_EC_PUBLIC_MASK ? 2 * bits : 0; /* multiplication and affine conversion */
  case TC_EC_OPERATION_VALIDATE:
    return bit & TC_EC_VALIDATE_MASK ? EC_POINT_VALIDATION_WORK : 0;
  case TC_EC_OPERATION_ECDH:
    return bit & TC_EC_ECDH_MASK ? 2 * bits + 1 : 0;
  case TC_EC_OPERATION_POINT_ADD:
    return bit & TC_EC_POINT_MASK ? bits + 2 * EC_POINT_VALIDATION_WORK : 0;
  case TC_EC_OPERATION_POINT_MULTIPLY:
    return bit & TC_EC_POINT_MASK ? 2 * bits + EC_POINT_VALIDATION_WORK : 0;
  case TC_EC_OPERATION_VERIFY:
    return bit & TC_EC_VERIFY_MASK ? 4 * bits + 1
                                   : 0; /* order inversion, two multiplications, affine */
  case TC_EC_OPERATION_SIGN:
    return bit & TC_EC_SIGN_MASK ? 3 * bits + 1 + (TC_ECDSA_SIGN_VERIFY ? 4 * bits + 1 : 0) : 0;
  case TC_EC_OPERATION_SIGN_RANDOM:
    return bit & TC_EC_SIGN_RANDOM_MASK ? 3 * bits + 1 + (TC_ECDSA_SIGN_VERIFY ? 4 * bits + 1 : 0)
                                        : 0;
  case TC_EC_OPERATION_SIGN_RFC6979:
    return bit & TC_EC_SIGN_RFC6979_SUPPORTED
               ? 3 * bits + 1 + (TC_ECDSA_SIGN_VERIFY ? 4 * bits + 1 : 0)
               : 0;
  case TC_EC_OPERATION_GENERATE:
    return bit & TC_EC_GENERATE_MASK ? 2 * bits + 1 : 0;
  }
  return 0;
}

#endif

#if EC_SECRET_MASK || TC_EC_VERIFY_MASK
static TC_EC_result charge(TC_EC_curve curve, TC_EC_operation operation, TC_work_budget* work)
{
  const uint32_t cost = TC_EC_operation_work(curve, operation);
  if (work->remaining < cost)
    return TC_EC_LIMIT;
  work->remaining -= cost;
  return TC_EC_OK;
}
#endif

/* A private scalar is in [1, n - 1]. Expects an initialized state. */
#if EC_SECRET_MASK
static int scalar_valid(ec_state* s, const word* scalar)
{
  const word nonzero = (word)~tc_mp_zero_mask(scalar, s->words);
  const word below_order = tc_mp_subtract(s->w->reduced, scalar, EC_FIELD(s, EC_N), s->words);
  return (int)(nonzero & below_order);
}

#endif

#if (TC_EC_SIGN_MASK | TC_EC_GENERATE_MASK) & TC_EC_CURVE_P521_BIT
/* Raw random candidates are fixed-width integers. Discard bits outside the
 * order width before rejection sampling. RFC 6979 already clears them. */
static void mask_random_scalar(TC_EC_curve curve, uint8_t* candidate)
{
  if (curve == TC_EC_P521)
    candidate[0] &= 1u;
}
#endif

#if TC_EC_POINT_MASK
static TC_EC_result point_operation(TC_EC_curve curve, TC_EC_operation operation, TC_bytes first,
                                    TC_bytes second, TC_buffer output, TC_EC_workspace* workspace,
                                    TC_work_budget* work)
{
  const TC_bytes inputs[] = {first, second};
  const TC_bytes writes[] = {{output.data, output.capacity},
                             {(const uint8_t*)workspace, sizeof *workspace},
                             {(const uint8_t*)work, sizeof *work}};
  if (!first.data || !second.data || !output.data ||
      !tc_internal_writes_disjoint(writes, 3, inputs, 2))
    return TC_EC_ARGUMENT;
  const size_t width = operation_bytes(curve, TC_EC_POINT_MASK);
  if (!width)
    return TC_EC_UNSUPPORTED;
  const size_t point_size = 1 + 2 * width;
  const int multiply = operation == TC_EC_OPERATION_POINT_MULTIPLY;
  if (first.length != (multiply ? width : point_size) || second.length != point_size ||
      (!multiply && first.data[0] != 4) || second.data[0] != 4)
    return TC_EC_INVALID;
  if (output.capacity < point_size)
    return TC_EC_LIMIT;
  const TC_EC_result status = charge(curve, operation, work);
  if (status != TC_EC_OK)
    return status;

  ec_state s;
  initialize(&s, workspace, curve);
  int valid;
  if (multiply) {
    import_value(&s, EC_FIELD(&s, EC_SCALAR), first.data);
    valid = scalar_valid(&s, EC_FIELD(&s, EC_SCALAR));
    valid &= import_affine(&s, second.data, width);
    multiply_point(&s);
  } else {
    valid = import_affine(&s, first.data, width);
    for (unsigned i = 0; i < 3; ++i)
      copy(&s, EC_FIELD(&s, i), EC_FIELD(&s, i + 3));
    valid &= import_affine(&s, second.data, width);
    /* Precompute the equal-input case just as the secret ladder does. */
    point_double(&s, 9, 0);
    point_add(&s, 0);
    for (unsigned i = 0; i < 3; ++i)
      copy(&s, EC_FIELD(&s, i), EC_FIELD(&s, i + 6));
  }
  /* Fermat exponentiation also runs for Z=0. Only the final status is public. */
  valid &= tc_mp_zero_mask(EC_FIELD(&s, 2), s.words) == 0;
  point_to_affine(&s);
  TC_TEST_DECLASSIFY(valid);
  if (valid)
    export_point(&s, output.data);
  TC_secure_zero(workspace, sizeof *workspace);
  return valid ? TC_EC_OK : TC_EC_INVALID;
}

TC_EC_result TC_EC_point_add(TC_EC_curve curve, TC_bytes left, TC_bytes right, TC_buffer output,
                             TC_EC_workspace* workspace, TC_work_budget* work)
{
  return point_operation(curve, TC_EC_OPERATION_POINT_ADD, left, right, output, workspace, work);
}

TC_EC_result TC_EC_point_multiply(TC_EC_curve curve, TC_bytes scalar, TC_bytes base,
                                  TC_buffer output, TC_EC_workspace* workspace,
                                  TC_work_budget* work)
{
  return point_operation(curve, TC_EC_OPERATION_POINT_MULTIPLY, scalar, base, output, workspace,
                         work);
}
#endif

#if EC_KEY_MASK
/* Public-key derivation exports the full point. ECDH exports only X.
 * The workspace is wiped. */
static TC_EC_result key_operation(TC_EC_curve curve, const uint8_t* scalar, const uint8_t* peer,
                                  uint8_t* output, TC_EC_workspace* workspace)
{
  ec_state s;
  TC_EC_result status = TC_EC_INVALID;
  initialize(&s, workspace, curve);
  import_value(&s, EC_FIELD(&s, EC_SCALAR), scalar);
  int scalar_is_valid = scalar_valid(&s, EC_FIELD(&s, EC_SCALAR));
  TC_TEST_DECLASSIFY(scalar_is_valid);
  if (!scalar_is_valid)
    goto done;
#if TC_EC_ECDH_MASK
  if (peer && !import_affine(&s, peer, s.bytes))
    goto done;
#else
  (void)peer;
#endif
  if (!TC_EC_ECDH_MASK || !peer)
    prepare_generator(&s);
  multiply_point(&s);
  /* A validated scalar and a validated point on these cofactor-one curves
   * can reach infinity here only on a computation fault. */
  word point_at_infinity = tc_mp_zero_mask(EC_FIELD(&s, 2), s.words);
  TC_TEST_DECLASSIFY(point_at_infinity);
  if (point_at_infinity)
    goto done;
  point_to_affine(&s);
  if (TC_EC_ECDH_MASK && peer)
    export_coordinate(&s, output, 0);
  else
    export_point(&s, output);
  status = TC_EC_OK;
done:
  TC_secure_zero(workspace, sizeof *workspace);
  return status;
}

#endif

#if TC_EC_PUBLIC_MASK
TC_EC_result TC_EC_public_key(TC_EC_curve curve, TC_bytes private_key, TC_buffer public_key,
                              TC_EC_workspace* workspace, TC_work_budget* work)
{
  const size_t bytes = operation_bytes(curve, TC_EC_PUBLIC_MASK);
  uint8_t point[1 + 2 * TC_EC_MAX_BYTES];
  const TC_bytes spans[] = {private_key,
                            {public_key.data, public_key.capacity},
                            {(const uint8_t*)workspace, sizeof *workspace},
                            {(const uint8_t*)work, sizeof *work}};
  if (!workspace || !work || !private_key.data || !public_key.data ||
      !tc_internal_writes_disjoint(spans, 4, NULL, 0))
    return TC_EC_ARGUMENT;
  if (!bytes)
    return TC_EC_UNSUPPORTED;
  if (private_key.length != bytes)
    return TC_EC_INVALID;
  if (public_key.capacity < 1 + 2 * bytes)
    return TC_EC_LIMIT;
  TC_EC_result status = charge(curve, TC_EC_OPERATION_PUBLIC_KEY, work);
  if (status != TC_EC_OK)
    return status;
  status = key_operation(curve, private_key.data, NULL, point, workspace);
  if (status == TC_EC_OK)
    memcpy(public_key.data, point, 1 + 2 * bytes);
  TC_secure_zero(point, sizeof point);
  return status;
}
#endif

#if TC_EC_GENERATE_MASK
TC_EC_result TC_EC_generate_key_pair(TC_EC_curve curve, TC_buffer private_key, TC_buffer public_key,
                                     TC_EC_workspace* workspace, TC_EC_execution* execution)
{
  const size_t bytes = operation_bytes(curve, TC_EC_GENERATE_MASK);
  uint8_t candidate[TC_EC_MAX_BYTES];
  uint8_t point[1 + 2 * TC_EC_MAX_BYTES];
  const TC_bytes spans[] = {{private_key.data, private_key.capacity},
                            {public_key.data, public_key.capacity},
                            {(const uint8_t*)workspace, sizeof *workspace},
                            {(const uint8_t*)execution, sizeof *execution}};
  if (!workspace || !execution || !execution->random.fill || !private_key.data ||
      !public_key.data || !tc_internal_writes_disjoint(spans, 4, NULL, 0))
    return TC_EC_ARGUMENT;
  if (!bytes)
    return TC_EC_UNSUPPORTED;
  if (private_key.capacity < bytes || public_key.capacity < 1 + 2 * bytes)
    return TC_EC_LIMIT;
  TC_EC_result status = TC_EC_LIMIT;
  for (size_t attempt = 0; attempt < execution->random_attempts; ++attempt) {
    status = charge(curve, TC_EC_OPERATION_GENERATE, &execution->work);
    if (status != TC_EC_OK)
      break;
    if (execution->random.fill(execution->random.context, candidate, bytes) != TC_OK) {
      status = TC_EC_ERROR;
      break;
    }
#if TC_EC_GENERATE_MASK & TC_EC_CURVE_P521_BIT
    mask_random_scalar(curve, candidate);
#endif
    /* SEC 1 3.2.1: an out-of-range draw is discarded. */
    status = key_operation(curve, candidate, NULL, point, workspace);
    if (status == TC_EC_OK) {
      memcpy(private_key.data, candidate, bytes);
      memcpy(public_key.data, point, 1 + 2 * bytes);
      break;
    }
    status = TC_EC_LIMIT;
  }
  TC_secure_zero(candidate, sizeof candidate);
  TC_secure_zero(point, sizeof point);
  return status;
}
#endif

#if TC_EC_ECDH_MASK
TC_EC_result TC_ECDH(TC_EC_curve curve, TC_bytes private_key, TC_bytes peer_public_key,
                     TC_buffer shared_secret, TC_EC_workspace* workspace, TC_work_budget* work)
{
  const size_t bytes = operation_bytes(curve, TC_EC_ECDH_MASK);
  uint8_t secret[TC_EC_MAX_BYTES];
  const TC_bytes spans[] = {private_key,
                            {shared_secret.data, shared_secret.capacity},
                            {(const uint8_t*)workspace, sizeof *workspace},
                            {(const uint8_t*)work, sizeof *work}};
  if (!workspace || !work || !private_key.data || !peer_public_key.data || !shared_secret.data ||
      !tc_internal_writes_disjoint(spans, 4, NULL, 0) ||
      !tc_internal_ranges_disjoint(peer_public_key.data, peer_public_key.length, shared_secret.data,
                                   shared_secret.capacity) ||
      !tc_internal_ranges_disjoint(peer_public_key.data, peer_public_key.length, workspace,
                                   sizeof *workspace) ||
      !tc_internal_ranges_disjoint(peer_public_key.data, peer_public_key.length, work,
                                   sizeof *work))
    return TC_EC_ARGUMENT;
  if (!bytes)
    return TC_EC_UNSUPPORTED;
  if (private_key.length != bytes || peer_public_key.length != 1 + 2 * bytes ||
      peer_public_key.data[0] != 4)
    return TC_EC_INVALID;
  if (shared_secret.capacity < bytes)
    return TC_EC_LIMIT;
  TC_EC_result status = charge(curve, TC_EC_OPERATION_ECDH, work);
  if (status != TC_EC_OK)
    return status;
  status = key_operation(curve, private_key.data, peer_public_key.data, secret, workspace);
  if (status == TC_EC_OK)
    memcpy(shared_secret.data, secret, bytes);
  TC_secure_zero(secret, sizeof secret);
  return status;
}

#endif

#if TC_EC_VALIDATE_MASK || TC_EC_CVC_VALIDATE_MASK
static TC_EC_result validate_public_key(TC_EC_curve curve, size_t bytes, TC_bytes public_key,
                                        TC_EC_workspace* workspace, TC_work_budget* work)
{
  ec_state s;
  if (!workspace || !work || !public_key.data ||
      !tc_internal_ranges_disjoint(workspace, sizeof *workspace, public_key.data,
                                   public_key.length) ||
      !tc_internal_ranges_disjoint(workspace, sizeof *workspace, work, sizeof *work) ||
      !tc_internal_ranges_disjoint(work, sizeof *work, public_key.data, public_key.length))
    return TC_EC_ARGUMENT;
  if (!bytes)
    return TC_EC_UNSUPPORTED;
  if (public_key.length != 1 + 2 * bytes)
    return TC_EC_INVALID;
  if (work->remaining < EC_POINT_VALIDATION_WORK)
    return TC_EC_LIMIT;
  work->remaining -= EC_POINT_VALIDATION_WORK;
  if (public_key.data[0] != 4)
    return TC_EC_INVALID;
  initialize(&s, workspace, curve);
  const TC_EC_result status = import_affine(&s, public_key.data, bytes) ? TC_EC_OK : TC_EC_INVALID;
  TC_secure_zero(workspace, sizeof *workspace);
  return status;
}
#endif

#if TC_EC_VALIDATE_MASK
TC_EC_result TC_EC_validate_public_key(TC_EC_curve curve, TC_bytes public_key,
                                       TC_EC_workspace* workspace, TC_work_budget* work)
{
  return validate_public_key(curve, operation_bytes(curve, TC_EC_VALIDATE_MASK), public_key,
                             workspace, work);
}
#endif

#if TC_EC_CVC_VALIDATE_MASK
size_t tc_ec_cvc_coordinate_bytes(TC_EC_curve curve)
{
  return operation_bytes(curve, TC_EC_CVC_VALIDATE_MASK);
}

TC_EC_result tc_ec_cvc_validate_public_key(TC_EC_curve curve, TC_bytes public_key,
                                           TC_EC_workspace* workspace)
{
  TC_work_budget work = {EC_POINT_VALIDATION_WORK};
  return validate_public_key(curve, tc_ec_cvc_coordinate_bytes(curve), public_key, workspace,
                             &work);
}
#endif

#if TC_EC_SIGN_MASK && defined(TC_TEST_ECDSA_FAULT)
/* Test seam: corrupts a signature between signing and self-verification. */
void (*tc_test_ecdsa_fault)(uint8_t* signature, size_t length);
#endif

#include "ecdsa_internal.h"

#undef EC_TEMP
#undef EC_FIELD

#if TC_EC_VERIFY_MASK
TC_EC_result TC_ECDSA_verify_digest(TC_EC_curve curve, TC_bytes public_key, TC_bytes digest,
                                    TC_bytes signature, TC_ECDSA_workspace* workspace,
                                    TC_work_budget* work)
{
  const size_t bytes = operation_bytes(curve, TC_EC_VERIFY_MASK);
  if (!workspace || !work || !public_key.data || !digest.data || !digest.length || !signature.data)
    return TC_EC_ARGUMENT;
  const TC_bytes writes[] = {{(const uint8_t*)workspace, sizeof *workspace},
                             {(const uint8_t*)work, sizeof *work}};
  const TC_bytes inputs[] = {public_key, digest, signature};
  if (!tc_internal_writes_disjoint(writes, 2, inputs, 3))
    return TC_EC_ARGUMENT;
  if (!bytes)
    return TC_EC_UNSUPPORTED;
  if (public_key.length != 1 + 2 * bytes || signature.length != 2 * bytes)
    return TC_EC_INVALID;
  TC_EC_result status = charge(curve, TC_EC_OPERATION_VERIFY, work);
  if (status != TC_EC_OK)
    return status;
  return verify(curve, bytes, public_key.data, digest.data, digest.length, signature.data,
                workspace);
}

#endif

#if TC_EC_SIGN_MASK
#if TC_EC_SIGN_RFC6979_SUPPORTED && TC_HMAC_CORE_ENABLED
#include "ec_rfc6979_internal.h"
#endif

#if TC_EC_SIGN_RFC6979_MASK
TC_EC_result TC_ECDSA_sign_digest(TC_EC_curve curve, const TC_ECDSA_sign_options* options,
                                  TC_bytes private_key, TC_bytes public_key, TC_bytes digest,
                                  TC_buffer signature, TC_ECDSA_workspace* workspace,
                                  TC_work_budget* work)
{
  /* Check storage before RFC 6979 reads the key and digest. */
  if (!options || !work ||
      !sign_storage_valid(private_key, public_key, digest, signature, workspace,
                          (TC_bytes){(const uint8_t*)work, sizeof *work},
                          (TC_bytes){(const uint8_t*)options, sizeof *options}))
    return TC_EC_ARGUMENT;
  const size_t bytes = operation_bytes(curve, TC_EC_SIGN_RFC6979_SUPPORTED);
  if (!bytes)
    return TC_EC_UNSUPPORTED;
#if TC_HMAC_CORE_ENABLED
  if (!rfc6979_hash_allowed(curve, options->hash))
    return TC_EC_UNSUPPORTED;
  const tc_hash_algorithm_info* hash = tc_hash_core_lookup(options->hash);
  if (!hash)
    return TC_EC_UNSUPPORTED;
  if (tc_hash_core_digest_bytes(hash) != digest.length)
    return TC_EC_ARGUMENT;
  const TC_EC_result preflight = sign_preflight(curve, bytes, private_key, public_key, signature,
                                                options->candidate_attempts, work->remaining);
  if (preflight != TC_EC_OK)
    return preflight;
  tc_rfc6979 state;
  if (tc_rfc6979_init(&state, hash, curve, private_key, digest, bytes, workspace) != TC_OK) {
    TC_secure_zero(&state, sizeof state);
    return TC_EC_ERROR;
  }
  TC_EC_execution execution = {{tc_rfc6979_fill, &state}, options->candidate_attempts, *work};
  const TC_EC_result result =
      sign_with_entropy(curve, TC_EC_SIGN_RFC6979_MASK, private_key, public_key, digest, signature,
                        workspace, &execution);
  *work = execution.work;
  TC_secure_zero(&state, sizeof state);
  return result;
#else
  (void)private_key;
  (void)public_key;
  (void)digest;
  (void)signature;
  (void)workspace;
  return TC_EC_UNSUPPORTED;
#endif
}

#endif

#if TC_EC_SIGN_RANDOM_MASK
TC_EC_result TC_ECDSA_sign_digest_external_random(TC_EC_curve curve, TC_bytes private_key,
                                                  TC_bytes public_key, TC_bytes digest,
                                                  TC_buffer signature,
                                                  TC_ECDSA_workspace* workspace,
                                                  TC_EC_execution* execution)
{
  return sign_with_entropy(curve, TC_EC_SIGN_RANDOM_MASK, private_key, public_key, digest,
                           signature, workspace, execution);
}
#endif
#endif /* TC_EC_SIGN_MASK */
#endif /* TC_ENABLE_EC */
