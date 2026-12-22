/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * AES-EAX (Bellare, Rogaway, Wagner) and EAX' (ANSI C12.22) authenticated
 * encryption. */
#include "aes_mac_core_internal.h"
#include "aes_tag_internal.h"

#if TC_AES_ENABLE_EAX || TC_AES_ENABLE_EAX_PRIME

/* EAX constants D = dbl(L) and Q = dbl(D) with L = E_K(0), which are the
 * CMAC subkeys. EAX needs only D. EAX' (ANSI C12.22) also chains from Q, and
 * defines its field values in the reference implementation's little-endian
 * byte order, so it uses the byte-reversed doubling. */
static TC_status tc_aes_eax_constants(const tc_aes_block_key* key, int prime,
                                      uint8_t d[TC_AES_BLOCKLEN], uint8_t q[TC_AES_BLOCKLEN])
{
  const tc_block_cipher cipher = tc_aes_block_cipher(key);
  return tc_mac_derive_subkeys(&cipher, TC_CMAC_RB_128, prime, d, q);
}

/* EAX OMAC with domain prefix [domain]_n when domain >= 0. A negative domain
 * selects the C12.22 CMAC' form, whose CBC chain starts from initial (D or
 * Q) without a prefix and whose padded-block subkey doubles in reverse. */
static TC_status tc_aes_eax_cmac(const tc_aes_block_key* key,
                                 const uint8_t initial[TC_AES_BLOCKLEN], int domain,
                                 const uint8_t* data, size_t length,
                                 const uint8_t d[TC_AES_BLOCKLEN], uint8_t result[TC_AES_BLOCKLEN])
{
  uint8_t prefix[TC_AES_BLOCKLEN] = {0};
  const TC_bytes parts[] = {{prefix, TC_AES_BLOCKLEN}, {data, length}};
  const tc_block_cipher cipher = tc_aes_block_cipher(key);
  const tc_mac_subkey subkey = {d, TC_CMAC_RB_128, domain < 0};
  prefix[TC_AES_BLOCKLEN - 1u] = (uint8_t)domain;
  return domain >= 0 ? tc_mac_cmac_parts(&cipher, NULL, parts, 2, &subkey, result)
                     : tc_mac_cmac_parts(&cipher, initial, parts + 1, 1, &subkey, result);
}

/* CTR over the full 128-bit counter N', wrapping modulo 2^128. The shared
 * loop in aes_mac.c explains why it stays apart from the SP 800-38A core. */
static TC_status tc_aes_eax_ctr_xor(const tc_aes_block_key* key,
                                    const uint8_t initial[TC_AES_BLOCKLEN], const uint8_t* input,
                                    uint8_t* output, size_t length, int prime)
{
  return tc_aes_mac_ctr_xor(key, initial, input, output, length,
                            (tc_aes_mac_ctr_bits){1u, 3u, (uint8_t)prime});
}

#if TC_AES_ENABLE_EAX

/* Decrypt when expected_tag is set, otherwise encrypt and write output_tag.
 * Exactly one tag pointer is set. */
static TC_status tc_aes_eax_crypt(TC_bytes key, uint8_t* schedule, TC_bytes nonce, TC_bytes aad,
                                  TC_bytes input_span, TC_buffer output_span,
                                  const uint8_t* expected_tag, uint8_t* output_tag, size_t tag_len)
{
  const uint8_t* input = input_span.data;
  const size_t input_len = input_span.length;
  uint8_t* output = output_span.data;
  const int decrypt = expected_tag != NULL;
  const tc_aes_block_key aes = {schedule, tc_aes_round_count(key.length)};
  struct {
    uint8_t nonce_mac[TC_AES_BLOCKLEN];
    uint8_t header_mac[TC_AES_BLOCKLEN];
    uint8_t message_mac[TC_AES_BLOCKLEN];
    uint8_t d[TC_AES_BLOCKLEN];
  } st;
  TC_status status = TC_ERROR;
  uint8_t i;

  if (key.data == NULL || !tc_internal_span_valid(nonce.data, nonce.length) ||
      !tc_internal_span_valid(aad.data, aad.length) || !tc_aes_text_ok(input_span, output_span) ||
      (expected_tag == NULL && output_tag == NULL) || tag_len == 0 || tag_len > TC_AES_BLOCKLEN ||
      !tc_internal_ranges_disjoint(output, input_len,
                                   decrypt ? (const void*)expected_tag : (const void*)output_tag,
                                   tag_len))
    return TC_ERROR;

  if (tc_aes_expand_variable(schedule, key) != TC_OK)
    goto done;
  if (tc_aes_eax_constants(&aes, 0, st.d, NULL) != TC_OK ||
      tc_aes_eax_cmac(&aes, NULL, 0, nonce.data, nonce.length, st.d, st.nonce_mac) != TC_OK ||
      tc_aes_eax_cmac(&aes, NULL, 1, aad.data, aad.length, st.d, st.header_mac) != TC_OK)
    goto done;

#if TC_AES_EAX_SEAL_MASK
  if (!decrypt && tc_aes_eax_ctr_xor(&aes, st.nonce_mac, input, output, input_len, 0) != TC_OK)
    goto done;
#endif
  if (tc_aes_eax_cmac(&aes, NULL, 2, decrypt ? input : output, input_len, st.d, st.message_mac) !=
      TC_OK)
    goto done;
  for (i = 0; i < tag_len; ++i)
    st.message_mac[i] ^= (uint8_t)(st.nonce_mac[i] ^ st.header_mac[i]);

  if (decrypt) {
#if TC_AES_EAX_OPEN_MASK
    status = TC_ct_equal((TC_bytes){st.message_mac, tag_len}, (TC_bytes){expected_tag, tag_len});
    /* Write plaintext only after authentication. */
    if (status == TC_OK)
      status = tc_aes_eax_ctr_xor(&aes, st.nonce_mac, input, output, input_len, 0);
#endif
  } else {
#if TC_AES_EAX_SEAL_MASK
    memcpy(output_tag, st.message_mac, tag_len);
    status = TC_OK;
#endif
  }

done:
  /* One-shot AEAD failure rule: after the argument checks, any failure wipes
   * the text output. Decrypt writes plaintext only after the tag verifies. */
  if (status != TC_OK && input_len != 0)
    TC_secure_zero(output, input_len);
  TC_secure_zero(schedule, (size_t)(aes.rounds + 1u) * TC_AES_BLOCKLEN);
  TC_secure_zero(&st, sizeof(st));
  return status;
}

/* EAX tags are the leading 1..16 bytes of the OMAC sum. short_tag selects
 * the lengths below TC_MIN_TAG_LEN. */
#if TC_AES_ENABLE_EAX
int tc_aes_eax_tag_class(size_t length)
{
  const int short_tag = length < TC_MIN_TAG_LEN;
  return tc_internal_tag_length_allowed(length, TC_AES_BLOCKLEN, short_tag) ? short_tag : -1;
}
#endif

#if TC_AES_EAX_SEAL_MASK
static TC_status tc_aes_eax_encrypt_with_policy(TC_bytes key, TC_bytes nonce, TC_bytes aad,
                                                TC_bytes plaintext, TC_buffer ciphertext,
                                                TC_buffer tag, int short_tag)
{
  if (!TC_AES_WIDTH_ALLOWED(TC_AES_EAX_SEAL_MASK, key.length) ||
      tc_aes_eax_tag_class(tag.capacity) != short_tag)
    return TC_ERROR;
  uint8_t schedule[TC_AES_MAX_SCHEDULE_BYTES(TC_AES_EAX_SEAL_MASK)];
  return tc_aes_eax_crypt(key, schedule, nonce, aad, plaintext, ciphertext, NULL, tag.data,
                          tag.capacity);
}
#endif

#if TC_AES_EAX_OPEN_MASK
static TC_status tc_aes_eax_decrypt_with_policy(TC_bytes key, TC_bytes nonce, TC_bytes aad,
                                                TC_bytes ciphertext, TC_bytes tag,
                                                TC_buffer plaintext, int short_tag)
{
  if (!TC_AES_WIDTH_ALLOWED(TC_AES_EAX_OPEN_MASK, key.length) || tag.data == NULL ||
      tc_aes_eax_tag_class(tag.length) != short_tag)
    return TC_ERROR;
  uint8_t schedule[TC_AES_MAX_SCHEDULE_BYTES(TC_AES_EAX_OPEN_MASK)];
  return tc_aes_eax_crypt(key, schedule, nonce, aad, ciphertext, plaintext, tag.data, NULL,
                          tag.length);
}
#endif

#if TC_AES_EAX_SEAL_MASK
TC_status TC_AES_EAX_encrypt(TC_bytes key, TC_bytes nonce, TC_bytes aad, TC_bytes plaintext,
                             TC_buffer ciphertext, TC_buffer tag)
{
  return tc_aes_eax_encrypt_with_policy(key, nonce, aad, plaintext, ciphertext, tag, 0);
}
#endif

#if TC_AES_EAX_OPEN_MASK
TC_status TC_AES_EAX_decrypt(TC_bytes key, TC_bytes nonce, TC_bytes aad, TC_bytes ciphertext,
                             TC_bytes tag, TC_buffer plaintext)
{
  return tc_aes_eax_decrypt_with_policy(key, nonce, aad, ciphertext, tag, plaintext, 0);
}
#endif

#if TC_AES_EAX_SEAL_MASK
TC_status TC_AES_EAX_encrypt_short_tag(TC_bytes key, TC_bytes nonce, TC_bytes aad,
                                       TC_bytes plaintext, TC_buffer ciphertext, TC_buffer tag)
{
  return tc_aes_eax_encrypt_with_policy(key, nonce, aad, plaintext, ciphertext, tag, 1);
}
#endif

#if TC_AES_EAX_OPEN_MASK
TC_status TC_AES_EAX_decrypt_short_tag(TC_bytes key, TC_bytes nonce, TC_bytes aad,
                                       TC_bytes ciphertext, TC_bytes tag, TC_buffer plaintext)
{
  return tc_aes_eax_decrypt_with_policy(key, nonce, aad, ciphertext, tag, plaintext, 1);
}
#endif

#endif /* EAX */

#if TC_AES_ENABLE_EAX_PRIME

/* Decrypt when expected_tag is set, otherwise encrypt and write output_tag.
 * Exactly one tag pointer is set. */
static TC_status tc_aes_eax_prime_crypt(TC_bytes key, uint8_t* schedule, TC_bytes cleartext,
                                        TC_bytes input_span, TC_buffer output_span,
                                        const uint8_t* expected_tag, uint8_t* output_tag)
{
  const uint8_t* input = input_span.data;
  const size_t input_len = input_span.length;
  uint8_t* output = output_span.data;
  const int decrypt = expected_tag != NULL;
  const tc_aes_block_key aes = {schedule, tc_aes_round_count(key.length)};
  struct {
    uint8_t d[TC_AES_BLOCKLEN];
    uint8_t q[TC_AES_BLOCKLEN];
    uint8_t nonce_mac[TC_AES_BLOCKLEN];
    uint8_t message_mac[TC_AES_BLOCKLEN];
  } st;
  uint8_t i;
  TC_status status = TC_ERROR;

  if (key.data == NULL || !tc_internal_span_valid(cleartext.data, cleartext.length) ||
      !tc_aes_text_ok(input_span, output_span) || (expected_tag == NULL && output_tag == NULL) ||
      !tc_internal_ranges_disjoint(output, input_len,
                                   decrypt ? (const void*)expected_tag : (const void*)output_tag,
                                   TC_AES_EAX_PRIME_TAG_LEN))
    return TC_ERROR;

  if (tc_aes_expand_variable(schedule, key) != TC_OK)
    goto done;
  if (tc_aes_eax_constants(&aes, 1, st.d, st.q) != TC_OK ||
      tc_aes_eax_cmac(&aes, st.d, -1, cleartext.data, cleartext.length, st.d, st.nonce_mac) !=
          TC_OK)
    goto done;

#if TC_AES_EAX_PRIME_SEAL_MASK
  if (!decrypt && tc_aes_eax_ctr_xor(&aes, st.nonce_mac, input, output, input_len, 1) != TC_OK)
    goto done;
#endif
  if (tc_aes_eax_cmac(&aes, st.q, -1, decrypt ? input : output, input_len, st.d, st.message_mac) !=
      TC_OK)
    goto done;
  /* EAX-prime takes the trailing four bytes in reverse order. */
  for (i = 0; i < TC_AES_EAX_PRIME_TAG_LEN; ++i) {
    const size_t offset = TC_AES_BLOCKLEN - 1u - i;
    st.message_mac[i] = (uint8_t)(st.message_mac[offset] ^ st.nonce_mac[offset]);
  }

  if (decrypt) {
#if TC_AES_EAX_PRIME_OPEN_MASK
    status = TC_ct_equal((TC_bytes){st.message_mac, TC_AES_EAX_PRIME_TAG_LEN},
                         (TC_bytes){expected_tag, TC_AES_EAX_PRIME_TAG_LEN});
    if (status == TC_OK)
      status = tc_aes_eax_ctr_xor(&aes, st.nonce_mac, input, output, input_len, 1);
#endif
  } else {
#if TC_AES_EAX_PRIME_SEAL_MASK
    memcpy(output_tag, st.message_mac, TC_AES_EAX_PRIME_TAG_LEN);
    status = TC_OK;
#endif
  }

done:
  /* One-shot AEAD failure rule: after the argument checks, any failure wipes
   * the text output. Decrypt writes plaintext only after the tag verifies. */
  if (status != TC_OK && input_len != 0)
    TC_secure_zero(output, input_len);
  TC_secure_zero(schedule, (size_t)(aes.rounds + 1u) * TC_AES_BLOCKLEN);
  TC_secure_zero(&st, sizeof(st));
  return status;
}

#if TC_AES_EAX_PRIME_SEAL_MASK
TC_status TC_AES_EAX_PRIME_encrypt(TC_bytes key, TC_bytes cleartext, TC_bytes plaintext,
                                   TC_buffer ciphertext, TC_buffer tag)
{
  if (!TC_AES_WIDTH_ALLOWED(TC_AES_EAX_PRIME_SEAL_MASK, key.length) ||
      tag.capacity < TC_AES_EAX_PRIME_TAG_LEN)
    return TC_ERROR;
  uint8_t schedule[TC_AES_MAX_SCHEDULE_BYTES(TC_AES_EAX_PRIME_SEAL_MASK)];
  return tc_aes_eax_prime_crypt(key, schedule, cleartext, plaintext, ciphertext, NULL, tag.data);
}
#endif

#if TC_AES_EAX_PRIME_OPEN_MASK
TC_status TC_AES_EAX_PRIME_decrypt(TC_bytes key, TC_bytes cleartext, TC_bytes ciphertext,
                                   TC_bytes tag, TC_buffer plaintext)
{
  if (!TC_AES_WIDTH_ALLOWED(TC_AES_EAX_PRIME_OPEN_MASK, key.length) || tag.data == NULL ||
      tag.length != TC_AES_EAX_PRIME_TAG_LEN)
    return TC_ERROR;
  uint8_t schedule[TC_AES_MAX_SCHEDULE_BYTES(TC_AES_EAX_PRIME_OPEN_MASK)];
  return tc_aes_eax_prime_crypt(key, schedule, cleartext, ciphertext, plaintext, tag.data, NULL);
}
#endif

#endif /* EAX_PRIME */

#endif /* EAX || EAX_PRIME */
