/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Block-cipher MAC building blocks shared by AES and DES: CBC-MAC chaining,
 * CMAC subkeys and finalization (SP 800-38B), and GF doubling. */
#include "mac_core_internal.h"
#include <string.h>
#if TC_MAC_CORE_ENABLED || TC_SCP_TDEA_CORE
TC_status tc_mac_cbc_block(const tc_block_cipher* cipher, uint8_t* mac, const uint8_t* block)
{
  tc_internal_xor(mac, block, cipher->block_size);
  return cipher->encrypt(cipher->key, mac);
}
#endif

#if TC_MAC_CORE_ENABLED

void tc_mac_gf_double(uint8_t* output, const uint8_t* input, size_t block_size, uint8_t reduction)
{
  uint8_t carry = 0;
  for (size_t i = block_size; i > 0; --i) {
    const size_t offset = i - 1;
    const uint8_t next = (uint8_t)(input[offset] >> 7);
    output[offset] = (uint8_t)((input[offset] << 1) | carry);
    carry = next;
  }
  output[block_size - 1] ^= (uint8_t)(reduction & (uint8_t)(0u - carry));
}

#if TC_ENABLE_AES && TC_AES_ENABLE_EAX_PRIME
void tc_mac_gf_double_reversed(uint8_t* output, const uint8_t* input, size_t block_size,
                               uint8_t reduction)
{
  uint8_t carry = 0;
  for (size_t i = 0; i < block_size; ++i) {
    const uint8_t next = (uint8_t)(input[i] >> 7);
    output[i] = (uint8_t)((input[i] << 1) | carry);
    carry = next;
  }
  output[0] ^= (uint8_t)(reduction & (uint8_t)(0u - carry));
}
#endif

static void tc_mac_double(uint8_t* output, const uint8_t* input, size_t width, uint8_t reduction,
                          int reversed)
{
#if TC_ENABLE_AES && TC_AES_ENABLE_EAX_PRIME
  if (reversed)
    tc_mac_gf_double_reversed(output, input, width, reduction);
  else
#else
  (void)reversed;
#endif
    tc_mac_gf_double(output, input, width, reduction);
}

TC_status tc_mac_derive_subkeys(const tc_block_cipher* cipher, uint8_t reduction, int reversed,
                                uint8_t* k1, uint8_t* k2)
{
  const size_t width = cipher->block_size;
  uint8_t l[TC_BLOCK_MAX] = {0};
  TC_status status = cipher->encrypt(cipher->key, l);
  if (status == TC_OK) {
    tc_mac_double(k1, l, width, reduction, reversed);
    if (k2)
      tc_mac_double(k2, k1, width, reduction, reversed);
  } else {
    TC_secure_zero(k1, width);
    if (k2)
      TC_secure_zero(k2, width);
  }
  TC_secure_zero(l, sizeof l);
  return status;
}

#endif

#if TC_MAC_CORE_ENABLED || TC_SCP_ENABLE_02
TC_status tc_mac_cbc_update(const tc_block_cipher* cipher, uint8_t* mac, uint8_t* block,
                            uint8_t* used, const uint8_t* data, size_t length, int retain_last)
{
  const size_t width = cipher->block_size;
  while (length) {
    if (*used == width) {
      if (tc_mac_cbc_block(cipher, mac, block) != TC_OK)
        return TC_ERROR;
      *used = 0;
    }
    if (!*used && (retain_last ? length > width : length >= width)) {
      if (tc_mac_cbc_block(cipher, mac, data) != TC_OK)
        return TC_ERROR;
      data += width;
      length -= width;
      continue;
    }
    size_t take = width - *used;
    if (take > length)
      take = length;
    memcpy(block + *used, data, take);
    *used = (uint8_t)(*used + take);
    data += take;
    length -= take;
  }
  if (!retain_last && *used == width) {
    if (tc_mac_cbc_block(cipher, mac, block) != TC_OK)
      return TC_ERROR;
    *used = 0;
  }
  return TC_OK;
}

#endif

#if TC_MAC_CORE_ENABLED
#if (TC_ENABLE_AES && TC_AES_ENABLE_CCM) || TC_DRBG_CTR_MODE_MASK(DF)
TC_status tc_mac_cbc_pad(const tc_block_cipher* cipher, uint8_t* mac, uint8_t* block, uint8_t* used)
{
  if (*used) {
    memset(block + *used, 0, cipher->block_size - *used);
    if (tc_mac_cbc_block(cipher, mac, block) != TC_OK)
      return TC_ERROR;
    *used = 0;
    memset(block, 0, cipher->block_size);
  }
  return TC_OK;
}
#endif

TC_status tc_mac_cmac_final(const tc_block_cipher* cipher, uint8_t* mac, uint8_t* block,
                            uint8_t used, const tc_mac_subkey* subkey, uint8_t* tag)
{
  const size_t width = cipher->block_size;
  uint8_t k2[TC_BLOCK_MAX];
  const uint8_t* last_subkey = subkey->k1;
  if (used != width) {
    memset(block + used, 0, width - used);
    block[used] = 0x80;
    tc_mac_double(k2, subkey->k1, width, subkey->reduction, subkey->reversed);
    last_subkey = k2;
  }
  tc_internal_xor(block, last_subkey, width);
  const TC_status status = tc_mac_cbc_block(cipher, mac, block);
  if (status == TC_OK)
    memcpy(tag, mac, width);
  TC_secure_zero(k2, sizeof k2);
  return status;
}

TC_status tc_mac_cmac_parts(const tc_block_cipher* cipher, const uint8_t* initial,
                            const TC_bytes* parts, size_t count, const tc_mac_subkey* subkey,
                            uint8_t* tag)
{
  uint8_t mac[TC_BLOCK_MAX] = {0}, block[TC_BLOCK_MAX] = {0};
  uint8_t used = 0;
  TC_status status = TC_OK;
  if (initial)
    memcpy(mac, initial, cipher->block_size);
  for (size_t i = 0; status == TC_OK && i < count; ++i)
    status = tc_mac_cbc_update(cipher, mac, block, &used, parts[i].data, parts[i].length, 1);
  if (status == TC_OK)
    status = tc_mac_cmac_final(cipher, mac, block, used, subkey, tag);
  TC_secure_zero(mac, sizeof mac);
  TC_secure_zero(block, sizeof block);
  return status;
}

TC_status tc_mac_cmac_oneshot(const tc_block_cipher* cipher, uint8_t reduction, TC_bytes msg,
                              TC_buffer tag, int short_tag)
{
  uint8_t k1[TC_BLOCK_MAX], full[TC_BLOCK_MAX];
  const tc_mac_subkey subkey = {k1, reduction, 0};
  TC_status status;
  if (tag.data == NULL ||
      !tc_internal_tag_length_allowed(tag.capacity, cipher->block_size, short_tag) ||
      !tc_internal_span_valid(msg.data, msg.length))
    return TC_ERROR;
  status = tc_mac_derive_subkeys(cipher, reduction, 0, k1, NULL);
  if (status == TC_OK)
    status = tc_mac_cmac_parts(cipher, NULL, &msg, 1, &subkey, full);
  if (status == TC_OK)
    memcpy(tag.data, full, tag.capacity);
  TC_secure_zero(k1, sizeof k1);
  TC_secure_zero(full, sizeof full);
  return status;
}

TC_status tc_mac_cmac_verify(const tc_block_cipher* cipher, uint8_t reduction, TC_bytes msg,
                             TC_bytes tag, int short_tag)
{
  uint8_t computed[TC_BLOCK_MAX];
  if (tag.data == NULL ||
      !tc_internal_tag_length_allowed(tag.length, cipher->block_size, short_tag))
    return TC_ERROR;
  return tc_internal_verify_tag(
      tc_mac_cmac_oneshot(cipher, reduction, msg, (TC_buffer){computed, tag.length}, short_tag),
      computed, sizeof computed, tag.data, tag.length);
}
#endif
