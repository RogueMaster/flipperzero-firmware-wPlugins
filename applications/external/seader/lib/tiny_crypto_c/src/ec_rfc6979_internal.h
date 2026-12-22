/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_EC_RFC6979_INTERNAL_H_
#define TC_EC_RFC6979_INTERNAL_H_

/* Deterministic nonce source for ECDSA signing. */
/* RFC 6979 section 3.2 HMAC_DRBG state: K and V, one digest each. */
typedef struct {
  const tc_hash_algorithm_info* hash;
  size_t digest_length;
  TC_HMAC_context hmac;
  uint8_t key[TC_HASH_CORE_MAX_DIGEST];
  uint8_t value[TC_HASH_CORE_MAX_DIGEST];
  uint8_t generated;
} tc_rfc6979;

/* Write HMAC_K(parts) into output, which may alias K or V. */
static TC_status tc_rfc6979_hmac(tc_rfc6979* state, const TC_bytes* parts, size_t count,
                                 uint8_t* output)
{
  return tc_hmac_core_parts(state->hash, &state->hmac, state->key, state->digest_length, parts,
                            count, output);
}

/* V = HMAC_K(V). */
static TC_status tc_rfc6979_next(tc_rfc6979* state)
{
  return tc_rfc6979_hmac(state, &(TC_bytes){state->value, state->digest_length}, 1, state->value);
}

/* Steps d through g of RFC 6979 section 3.2, or the retry update in step h.3
 * when private_key is empty: K = HMAC_K(V || separator || x || h1), then
 * V = HMAC_K(V). */
static TC_status tc_rfc6979_reseed(tc_rfc6979* state, uint8_t separator, TC_bytes private_key,
                                   TC_bytes reduced_digest)
{
  const TC_bytes parts[] = {
      {state->value, state->digest_length}, {&separator, 1}, private_key, reduced_digest};
  TC_status status = tc_rfc6979_hmac(state, parts, private_key.data ? 4 : 2, state->key);
  if (status == TC_OK)
    status = tc_rfc6979_next(state);
  return status;
}

static TC_status tc_rfc6979_fill(void* context, uint8_t* output, size_t length)
{
  tc_rfc6979* state = (tc_rfc6979*)context;
  if (state->generated &&
      tc_rfc6979_reseed(state, 0, (TC_bytes){NULL, 0}, (TC_bytes){NULL, 0}) != TC_OK)
    return TC_ERROR;
  for (size_t written = 0; written < length;) {
    if (tc_rfc6979_next(state) != TC_OK)
      return TC_ERROR;
    const size_t take =
        length - written < state->digest_length ? length - written : state->digest_length;
    memcpy(output + written, state->value, take);
    written += take;
  }
#if TC_EC_SIGN_RFC6979_SUPPORTED & TC_EC_CURVE_P521_BIT
  if (length == P521_BYTES) {
    /* bits2int keeps the leading 521 bits of the generated stream. */
    uint8_t carry = 0;
    for (size_t i = 0; i < length; ++i) {
      const uint8_t octet = output[i];
      output[i] = (uint8_t)((octet >> 7) | carry);
      carry = (uint8_t)(octet << 1);
    }
  }
#endif
  state->generated = 1;
  return TC_OK;
}

/* RFC 6979 section 2.3.4 bits2octets(h1): the FIPS 186-5 digest scalar from
 * digest_scalar, written big-endian into all TC_EC_MAX_BYTES of output so
 * the octets are its last bytes. workspace is scratch and is wiped. */
static void tc_rfc6979_digest_octets(TC_EC_curve curve, TC_bytes digest,
                                     uint8_t output[TC_EC_MAX_BYTES], TC_ECDSA_workspace* workspace)
{
  ec_state s;
  initialize(&s, &workspace->ec, curve);
  memset(workspace->scalars[1], 0, sizeof workspace->scalars[1]);
  digest_scalar(&s, workspace->scalars[1], digest.data, digest.length);
  tc_mp_to_be(output, workspace->scalars[1], TC_EC_MAX_BYTES);
  TC_secure_zero(workspace, sizeof *workspace);
}

/* Steps b through g of RFC 6979 section 3.2. The caller checked that hash
 * produces digest.length bytes. */
static TC_status tc_rfc6979_init(tc_rfc6979* state, const tc_hash_algorithm_info* hash,
                                 TC_EC_curve curve, TC_bytes private_key, TC_bytes digest,
                                 size_t bytes, TC_ECDSA_workspace* workspace)
{
  memset(state, 0, sizeof *state);
  state->hash = hash;
  state->digest_length = digest.length;
  memset(state->value, 1, state->digest_length);
  uint8_t reduced[TC_EC_MAX_BYTES];
  if (bytes > sizeof reduced)
    return TC_ERROR;
  tc_rfc6979_digest_octets(curve, digest, reduced, workspace);
  const TC_bytes octets = {reduced + sizeof reduced - bytes, bytes};
  TC_status status = tc_rfc6979_reseed(state, 0, private_key, octets);
  if (status == TC_OK)
    status = tc_rfc6979_reseed(state, 1, private_key, octets);
  TC_secure_zero(reduced, sizeof reduced);
  return status;
}

static int rfc6979_hash_allowed(TC_EC_curve curve, TC_hash_algorithm hash)
{
  const ec_curve_info* info = curve_info(curve);
  if (!info)
    return 0;
  const unsigned bit = info->bit;
  switch (hash) {
#if TC_ENABLE_SHA1
  case TC_HASH_SHA1:
    return (bit & TC_EC_CURVE_SELECTION(TC_EC_RFC6979_SHA1_CURVES)) != 0;
#endif
#if TC_ENABLE_SHA224
  case TC_HASH_SHA224:
    return (bit & TC_EC_CURVE_SELECTION(TC_EC_RFC6979_SHA224_CURVES)) != 0;
#endif
#if TC_ENABLE_SHA256
  case TC_HASH_SHA256:
    return (bit & TC_EC_CURVE_SELECTION(TC_EC_RFC6979_SHA256_CURVES)) != 0;
#endif
#if TC_ENABLE_SHA384
  case TC_HASH_SHA384:
    return (bit & TC_EC_CURVE_SELECTION(TC_EC_RFC6979_SHA384_CURVES)) != 0;
#endif
#if TC_ENABLE_SHA512
  case TC_HASH_SHA512:
    return (bit & TC_EC_CURVE_SELECTION(TC_EC_RFC6979_SHA512_CURVES)) != 0;
#endif
  default:
    return 0;
  }
}

#endif /* TC_EC_RFC6979_INTERNAL_H_ */
