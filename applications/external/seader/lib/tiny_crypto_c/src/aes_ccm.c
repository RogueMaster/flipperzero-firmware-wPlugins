/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "aes_mac_core_internal.h"
#include "counter_internal.h"
#include "aes_tag_internal.h"

#if TC_AES_ENABLE_CCM

#define TC_AES_CCM_MIN_NONCE_LEN 7u
#define TC_AES_CCM_MAX_NONCE_LEN 13u

/* SP 800-38C A.1 permits tags of 4..16 even bytes. short_tag selects the
 * lengths below TC_MIN_TAG_LEN, so each length has one entry point. */
int tc_aes_ccm_tag_class(size_t length)
{
  const int short_tag = length < TC_MIN_TAG_LEN;
  if (length < 4 || (length & 1u) ||
      !tc_internal_tag_length_allowed(length, TC_AES_BLOCKLEN, short_tag))
    return -1;
  return short_tag;
}

static unsigned tc_aes_ccm_length_field_size(size_t nonce_len)
{
  return (unsigned)(15u - nonce_len);
}

static int tc_aes_ccm_payload_length_is_valid(size_t nonce_len, size_t length)
{
  const unsigned q = tc_aes_ccm_length_field_size(nonce_len);

  if (q == sizeof(uint64_t))
    return 1;
  return (uint64_t)length <= ((UINT64_C(1) << (8u * q)) - 1u);
}

static void tc_aes_ccm_store_length(uint8_t* dst, uint64_t value, unsigned length)
{
  while (length-- != 0) {
    dst[length] = (uint8_t)value;
    value >>= 8;
  }
}

/* SP 800-38C A.2.2 encodes the associated data length in 2, 6 or 10 bytes. */
static size_t tc_aes_ccm_aad_header(uint8_t header[10], uint64_t length)
{
  if (length < 0xff00u) {
    tc_aes_ccm_store_length(header, length, 2);
    return 2;
  }
  const unsigned width = length <= UINT32_MAX ? 4 : 8;
  header[0] = 0xff;
  header[1] = width == 4 ? 0xfe : 0xff;
  tc_aes_ccm_store_length(header + 2, length, width);
  return 2 + width;
}

static void tc_aes_ccm_make_counter(uint8_t* counter, const uint8_t* nonce, size_t nonce_len,
                                    uint64_t value)
{
  const unsigned q = tc_aes_ccm_length_field_size(nonce_len);

  memset(counter, 0, TC_AES_BLOCKLEN);
  counter[0] = (uint8_t)(q - 1u);
  memcpy(counter + 1, nonce, nonce_len);
  tc_aes_ccm_store_length(counter + 1 + nonce_len, value, q);
}

/* The counter occupies the low q bytes of the block (SP 800-38C A.3). The
 * payload limit keeps the block count below 2^(8q), so the full-block
 * increment of the shared AEAD keystream never carries into the nonce. */
static const tc_aes_mac_ctr_bits tc_aes_ccm_counter_bits = {0, 0, 0};

/* Each direction owns its schedule, sized for the allowed key widths.
 * Packet scratch holds the MAC, a partial block and both counter streams. */
typedef struct {
  tc_aes_block_key key;
  tc_block_cipher cipher;
  uint8_t mac[TC_AES_BLOCKLEN];
  uint8_t block[TC_AES_BLOCKLEN];
  uint8_t work[TC_AES_BLOCKLEN]; /* B0, AAD length, private counter, then tag */
  uint8_t counter[TC_AES_BLOCKLEN];
  uint8_t s0[TC_AES_BLOCKLEN];
  uint8_t used;
} tc_aes_ccm_packet;

static int tc_aes_ccm_inputs_valid(TC_bytes key, TC_bytes nonce, TC_bytes aad, TC_bytes input,
                                   TC_buffer output, TC_bytes tag)
{
  return tc_internal_span_valid(key.data, key.length) && nonce.data && tag.data &&
         tc_internal_span_valid(aad.data, aad.length) && tc_aes_text_ok(input, output) &&
         nonce.length >= TC_AES_CCM_MIN_NONCE_LEN && nonce.length <= TC_AES_CCM_MAX_NONCE_LEN &&
         tc_aes_ccm_payload_length_is_valid(nonce.length, input.length) &&
         tc_internal_ranges_disjoint(output.data, input.length, tag.data, tag.length);
}

static TC_status tc_aes_ccm_start(tc_aes_ccm_packet* packet, uint8_t* schedule, TC_bytes key,
                                  TC_bytes nonce, TC_bytes aad, size_t length, size_t tag_length)
{
  memset(packet, 0, sizeof *packet);
  packet->key = (tc_aes_block_key){schedule, tc_aes_round_count(key.length)};
  packet->cipher = tc_aes_block_cipher(&packet->key);
  const unsigned q = tc_aes_ccm_length_field_size(nonce.length);
  packet->work[0] = (uint8_t)((aad.length ? 0x40u : 0u) | (uint8_t)(((tag_length - 2u) / 2u) << 3) |
                              (uint8_t)(q - 1u));
  memcpy(packet->work + 1, nonce.data, nonce.length);
  tc_aes_ccm_store_length(packet->work + 1 + nonce.length, (uint64_t)length, q);
  if (tc_aes_expand_variable(schedule, key) != TC_OK ||
      tc_mac_cbc_block(&packet->cipher, packet->mac, packet->work) != TC_OK)
    return TC_ERROR;

  if (aad.length) {
    const size_t header = tc_aes_ccm_aad_header(packet->work, aad.length);
    if (tc_mac_cbc_update(&packet->cipher, packet->mac, packet->block, &packet->used, packet->work,
                          header, 0) != TC_OK ||
        tc_mac_cbc_update(&packet->cipher, packet->mac, packet->block, &packet->used, aad.data,
                          aad.length, 0) != TC_OK ||
        tc_mac_cbc_pad(&packet->cipher, packet->mac, packet->block, &packet->used) != TC_OK)
      return TC_ERROR;
  }

  /* S0 encrypts Ctr0, and the payload starts at Ctr1 (SP 800-38C 6.1). */
  tc_aes_ccm_make_counter(packet->counter, nonce.data, nonce.length, 0);
  memcpy(packet->s0, packet->counter, TC_AES_BLOCKLEN);
  if (tc_aes_cipher_rounds((state_t*)packet->s0, schedule, packet->key.rounds) != TC_OK)
    return TC_ERROR;
  tc_internal_increment_be(packet->counter, TC_AES_BLOCKLEN);
  return TC_OK;
}

static TC_status tc_aes_ccm_tag(tc_aes_ccm_packet* packet)
{
  if (tc_mac_cbc_pad(&packet->cipher, packet->mac, packet->block, &packet->used) != TC_OK)
    return TC_ERROR;
  for (size_t i = 0; i < TC_AES_BLOCKLEN; ++i)
    packet->work[i] = (uint8_t)(packet->mac[i] ^ packet->s0[i]);
  return TC_OK;
}

static void tc_aes_ccm_clear(tc_aes_ccm_packet* packet, uint8_t* schedule, TC_status status,
                             uint8_t* output, size_t length)
{
  /* After argument checks, a failure wipes the text output, including
   * in-place ciphertext after a tag mismatch. */
  if (status != TC_OK && length)
    TC_secure_zero(output, length);
  TC_secure_zero(schedule, (size_t)(packet->key.rounds + 1u) * TC_AES_BLOCKLEN);
  TC_secure_zero(packet, sizeof *packet);
}

#if TC_AES_CCM_SEAL_MASK
static TC_status tc_aes_ccm_seal(TC_bytes key, TC_bytes nonce, TC_bytes aad, TC_bytes plaintext,
                                 TC_buffer ciphertext, TC_buffer tag)
{
  if (!TC_AES_WIDTH_ALLOWED(TC_AES_CCM_SEAL_MASK, key.length) ||
      !tc_aes_ccm_inputs_valid(key, nonce, aad, plaintext, ciphertext,
                               (TC_bytes){tag.data, tag.capacity}))
    return TC_ERROR;
  uint8_t schedule[TC_AES_MAX_SCHEDULE_BYTES(TC_AES_CCM_SEAL_MASK)];
  tc_aes_ccm_packet packet;
  TC_status status = TC_ERROR;
  /* Read all plaintext into the MAC before CTR writes in-place output. */
  if (tc_aes_ccm_start(&packet, schedule, key, nonce, aad, plaintext.length, tag.capacity) ==
          TC_OK &&
      tc_mac_cbc_update(&packet.cipher, packet.mac, packet.block, &packet.used, plaintext.data,
                        plaintext.length, 0) == TC_OK &&
      tc_aes_mac_ctr_xor(&packet.key, packet.counter, plaintext.data, ciphertext.data,
                         plaintext.length, tc_aes_ccm_counter_bits) == TC_OK &&
      tc_aes_ccm_tag(&packet) == TC_OK) {
    memcpy(tag.data, packet.work, tag.capacity);
    status = TC_OK;
  }
  tc_aes_ccm_clear(&packet, schedule, status, ciphertext.data, plaintext.length);
  return status;
}

TC_status TC_AES_CCM_encrypt(TC_bytes key, TC_bytes nonce, TC_bytes aad, TC_bytes plaintext,
                             TC_buffer ciphertext, TC_buffer tag)
{
  if (tc_aes_ccm_tag_class(tag.capacity) != 0)
    return TC_ERROR;
  return tc_aes_ccm_seal(key, nonce, aad, plaintext, ciphertext, tag);
}

TC_status TC_AES_CCM_encrypt_short_tag(TC_bytes key, TC_bytes nonce, TC_bytes aad,
                                       TC_bytes plaintext, TC_buffer ciphertext, TC_buffer tag)
{
  if (tc_aes_ccm_tag_class(tag.capacity) != 1)
    return TC_ERROR;
  return tc_aes_ccm_seal(key, nonce, aad, plaintext, ciphertext, tag);
}
#endif

#if TC_AES_CCM_OPEN_MASK
/* The first CTR pass supplies private plaintext blocks to CBC-MAC. Keep
 * Ctr1 intact so authenticated ciphertext can be decrypted in place. */
static TC_status tc_aes_ccm_authenticate(tc_aes_ccm_packet* packet, TC_bytes ciphertext,
                                         TC_bytes tag)
{
  uint8_t plain[TC_AES_BLOCKLEN];
  TC_status status = TC_ERROR;
  memcpy(packet->work, packet->counter, TC_AES_BLOCKLEN);
  size_t offset = 0;
  while (offset < ciphertext.length) {
    const size_t remaining = ciphertext.length - offset;
    const size_t length = remaining < TC_AES_BLOCKLEN ? remaining : TC_AES_BLOCKLEN;
    if (tc_aes_mac_ctr_xor(&packet->key, packet->work, ciphertext.data + offset, plain, length,
                           tc_aes_ccm_counter_bits) != TC_OK ||
        tc_mac_cbc_update(&packet->cipher, packet->mac, packet->block, &packet->used, plain, length,
                          0) != TC_OK)
      goto cleanup;
    tc_internal_increment_be(packet->work, TC_AES_BLOCKLEN);
    offset += length;
  }
  if (tc_aes_ccm_tag(packet) == TC_OK)
    status = TC_ct_equal((TC_bytes){packet->work, tag.length}, tag);
cleanup:
  TC_secure_zero(plain, sizeof plain);
  return status;
}

static TC_status tc_aes_ccm_open(TC_bytes key, TC_bytes nonce, TC_bytes aad, TC_bytes ciphertext,
                                 TC_bytes tag, TC_buffer plaintext)
{
  if (!TC_AES_WIDTH_ALLOWED(TC_AES_CCM_OPEN_MASK, key.length) ||
      !tc_aes_ccm_inputs_valid(key, nonce, aad, ciphertext, plaintext, tag))
    return TC_ERROR;
  uint8_t schedule[TC_AES_MAX_SCHEDULE_BYTES(TC_AES_CCM_OPEN_MASK)];
  tc_aes_ccm_packet packet;
  TC_status status =
      tc_aes_ccm_start(&packet, schedule, key, nonce, aad, ciphertext.length, tag.length);
  if (status == TC_OK)
    status = tc_aes_ccm_authenticate(&packet, ciphertext, tag);
  if (status == TC_OK)
    status = tc_aes_mac_ctr_xor(&packet.key, packet.counter, ciphertext.data, plaintext.data,
                                ciphertext.length, tc_aes_ccm_counter_bits);
  tc_aes_ccm_clear(&packet, schedule, status, plaintext.data, ciphertext.length);
  return status;
}

TC_status TC_AES_CCM_decrypt(TC_bytes key, TC_bytes nonce, TC_bytes aad, TC_bytes ciphertext,
                             TC_bytes tag, TC_buffer plaintext)
{
  if (tc_aes_ccm_tag_class(tag.length) != 0)
    return TC_ERROR;
  return tc_aes_ccm_open(key, nonce, aad, ciphertext, tag, plaintext);
}

TC_status TC_AES_CCM_decrypt_short_tag(TC_bytes key, TC_bytes nonce, TC_bytes aad,
                                       TC_bytes ciphertext, TC_bytes tag, TC_buffer plaintext)
{
  if (tc_aes_ccm_tag_class(tag.length) != 1)
    return TC_ERROR;
  return tc_aes_ccm_open(key, nonce, aad, ciphertext, tag, plaintext);
}
#endif
#endif
