/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * AES-SIV deterministic authenticated encryption (RFC 5297). */
#include "aes_mac_core_internal.h"

#if TC_AES_ENABLE_SIV
/* AES-CMAC under the S2V key over one or two concatenated parts. */
static TC_status tc_aes_siv_cmac(const tc_block_cipher* cipher, const uint8_t k1[TC_AES_BLOCKLEN],
                                 const TC_bytes* parts, size_t count, uint8_t out[TC_AES_BLOCKLEN])
{
  return tc_mac_cmac_parts(cipher, NULL, parts, count, TC_AES_CMAC_SUBKEY(k1), out);
}

static TC_status tc_aes_siv_s2v(const tc_aes_block_key* key, const TC_bytes* ad, size_t ad_count,
                                TC_bytes final, uint8_t v[TC_AES_BLOCKLEN])
{
  const uint8_t* last = final.data;
  const size_t last_len = final.length;
  static const uint8_t zero[TC_AES_BLOCKLEN] = {0};
  const tc_block_cipher cipher = tc_aes_block_cipher(key);
  uint8_t d[TC_AES_BLOCKLEN];
  uint8_t tmp[TC_AES_BLOCKLEN];
  /* The last CMAC input block: the xorend block of a long final part, or the
   * padded single block of a short one. */
  uint8_t block[TC_AES_BLOCKLEN];
  uint8_t k1[TC_AES_BLOCKLEN];
  size_t i;
  TC_status status;

  /* Every S2V component uses the same CMAC key, so derive its subkey once. */
  status = tc_aes_cmac_generate_subkey(key->round_key, key->rounds, k1);
  if (status != TC_OK)
    goto done;
  status = tc_aes_siv_cmac(&cipher, k1, &(TC_bytes){zero, TC_AES_BLOCKLEN}, 1, d);
  if (status != TC_OK)
    goto done;
  for (i = 0; i < ad_count; ++i) {
    uint8_t j;
    status = tc_aes_siv_cmac(&cipher, k1, &ad[i], 1, tmp);
    if (status != TC_OK)
      goto done;
    tc_aes_gf128_double(d);
    for (j = 0; j < TC_AES_BLOCKLEN; ++j)
      d[j] ^= tmp[j];
  }

  if (last_len >= TC_AES_BLOCKLEN) {
    /* Compute CMAC over last xorend D, i.e. prefix || (suffix xor D). */
    memcpy(block, last + (last_len - TC_AES_BLOCKLEN), TC_AES_BLOCKLEN);
    for (i = 0; i < TC_AES_BLOCKLEN; ++i)
      block[i] ^= d[i];
    const TC_bytes parts[] = {{last, last_len - TC_AES_BLOCKLEN}, {block, TC_AES_BLOCKLEN}};
    status = tc_aes_siv_cmac(&cipher, k1, parts, 2, v);
  } else {
    /* The single-block CMAC input is dbl(D) xor pad(last). */
    uint8_t j;
    memcpy(block, d, TC_AES_BLOCKLEN);
    tc_aes_gf128_double(block);
    memset(tmp, 0, TC_AES_BLOCKLEN);
    if (last_len != 0 && last != NULL)
      memcpy(tmp, last, last_len);
    tmp[last_len] = 0x80;
    for (j = 0; j < TC_AES_BLOCKLEN; ++j)
      block[j] ^= tmp[j];
    status = tc_aes_siv_cmac(&cipher, k1, &(TC_bytes){block, TC_AES_BLOCKLEN}, 1, v);
  }

done:
  TC_secure_zero(d, sizeof(d));
  TC_secure_zero(tmp, sizeof(tmp));
  TC_secure_zero(block, sizeof(block));
  TC_secure_zero(k1, sizeof(k1));
  return status;
}

static TC_status tc_aes_siv_ctr(const tc_aes_block_key* key, const uint8_t v[TC_AES_BLOCKLEN],
                                const uint8_t* input, uint8_t* output, size_t length)
{
  /* RFC 5297 section 2.5 clears bit 63 and bit 31 of the synthetic IV and
   * increments the 128-bit counter. The shared loop in aes_mac.c explains
   * why it stays apart from the SP 800-38A core. */
  return tc_aes_mac_ctr_xor(key, v, input, output, length, (tc_aes_mac_ctr_bits){8u, 12u, 1u});
}

static TC_status tc_aes_siv_crypt(TC_bytes key, uint8_t* schedule, const TC_bytes* ad,
                                  size_t ad_count, TC_bytes input, TC_buffer output,
                                  uint8_t v[TC_AES_SIV_V_LEN], int decrypt)
{
  const size_t input_len = input.length;
  TC_status status = TC_ERROR;

  /* Decrypt reads K1 and AD after writing candidate plaintext. */
  if (key.data == NULL || ad_count > TC_AES_SIV_MAX_AD || !tc_aes_text_ok(input, output) ||
      !tc_internal_ranges_disjoint(key.data, key.length, output.data, input_len) ||
      !tc_internal_parts_valid(ad, ad_count, output.data, input_len))
    return TC_ERROR;

  const size_t width = key.length / 2;
  const TC_bytes k1 = {key.data, width};
  const TC_bytes k2 = {key.data + width, width};
  /* Reuse one schedule for the two phases. */
  const tc_aes_block_key aes = {schedule, tc_aes_round_count(width)};

  if (decrypt) {
#if TC_AES_SIV_OPEN_MASK
    uint8_t computed[TC_AES_BLOCKLEN];
    status = tc_aes_expand_variable(schedule, k2);
    if (status == TC_OK)
      status = tc_aes_siv_ctr(&aes, v, input.data, output.data, input_len);
    if (status == TC_OK)
      status = tc_aes_expand_variable(schedule, k1);
    if (status == TC_OK)
      status = tc_aes_siv_s2v(&aes, ad, ad_count, (TC_bytes){output.data, input_len}, computed);
    if (status == TC_OK)
      status = TC_ct_equal((TC_bytes){computed, TC_AES_BLOCKLEN}, (TC_bytes){v, TC_AES_BLOCKLEN});
    TC_secure_zero(computed, sizeof(computed));
#endif
  } else {
#if TC_AES_SIV_SEAL_MASK
    status = tc_aes_expand_variable(schedule, k1);
    if (status == TC_OK)
      status = tc_aes_siv_s2v(&aes, ad, ad_count, input, v);
    if (status == TC_OK)
      status = tc_aes_expand_variable(schedule, k2);
    if (status == TC_OK)
      status = tc_aes_siv_ctr(&aes, v, input.data, output.data, input_len);
#endif
  }

  /* SIV decrypts before authenticating (RFC 5297 section 2.7). Any failure
   * discards the candidate plaintext or partial ciphertext. */
  if (status != TC_OK && input_len != 0)
    TC_secure_zero(output.data, input_len);
  TC_secure_zero(schedule, (size_t)(aes.rounds + 1u) * TC_AES_BLOCKLEN);
  return status;
}

#if TC_AES_SIV_SEAL_MASK
TC_status TC_AES_SIV_encrypt(TC_bytes key, const TC_bytes* ad, size_t ad_count, TC_bytes plaintext,
                             TC_buffer v, TC_buffer ciphertext)
{
  uint8_t local_v[TC_AES_SIV_V_LEN];
  TC_status status;

  if ((key.length & 1u) || !TC_AES_WIDTH_ALLOWED(TC_AES_SIV_SEAL_MASK, key.length / 2) ||
      v.data == NULL || v.capacity < TC_AES_SIV_V_LEN)
    return TC_ERROR;
  /*
   * V is written after ciphertext. If they overlap, the post-encrypt copy
   * would clobber ciphertext (exact or partial). Stage V for pt alias only.
   */
  if (!tc_internal_ranges_disjoint(v.data, TC_AES_SIV_V_LEN, ciphertext.data, plaintext.length))
    return TC_ERROR;
  uint8_t schedule[TC_AES_MAX_SCHEDULE_BYTES(TC_AES_SIV_SEAL_MASK)];
  status = tc_aes_siv_crypt(key, schedule, ad, ad_count, plaintext, ciphertext, local_v, 0);
  if (status == TC_OK)
    memcpy(v.data, local_v, TC_AES_SIV_V_LEN);
  TC_secure_zero(local_v, sizeof(local_v));
  return status;
}
#endif

#if TC_AES_SIV_OPEN_MASK
TC_status TC_AES_SIV_decrypt(TC_bytes key, const TC_bytes* ad, size_t ad_count, TC_bytes v,
                             TC_bytes ciphertext, TC_buffer plaintext)
{
  uint8_t local_v[TC_AES_SIV_V_LEN];
  TC_status status;

  if ((key.length & 1u) || !TC_AES_WIDTH_ALLOWED(TC_AES_SIV_OPEN_MASK, key.length / 2) ||
      v.data == NULL || v.length != TC_AES_SIV_V_LEN)
    return TC_ERROR;
  if (!tc_internal_ranges_disjoint(v.data, TC_AES_SIV_V_LEN, plaintext.data, ciphertext.length))
    return TC_ERROR;
  uint8_t schedule[TC_AES_MAX_SCHEDULE_BYTES(TC_AES_SIV_OPEN_MASK)];
  memcpy(local_v, v.data, TC_AES_SIV_V_LEN);
  status = tc_aes_siv_crypt(key, schedule, ad, ad_count, ciphertext, plaintext, local_v, 1);
  TC_secure_zero(local_v, sizeof(local_v));
  return status;
}
#endif

#endif /* SIV */
