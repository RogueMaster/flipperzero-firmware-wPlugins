/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_MAC_CORE_INTERNAL_H_
#define TC_MAC_CORE_INTERNAL_H_
#include "block_cipher_internal.h"

/* Builds with a MAC user: AES-CMAC (fixed or dynamic key), CCM, EAX, EAX',
 * SIV, DES CMAC and ISO 9797-1 MACs, and the CTR_DRBG derivation function. */
#define TC_MAC_CORE_ENABLED                                                                        \
  ((TC_ENABLE_AES &&                                                                               \
    (TC_AES_ENABLE_CMAC || TC_AES_DYNAMIC_CMAC_PROVIDER || TC_AES_DYNAMIC_CMAC_VERIFY_MASK ||      \
     TC_AES_ENABLE_CCM || TC_AES_ENABLE_EAX || TC_AES_ENABLE_EAX_PRIME || TC_AES_ENABLE_SIV)) ||   \
   TC_DES_ISO9797_MASK || TC_DES_CMAC_GENERATE_MASK || TC_DES_CMAC_VERIFY_MASK ||                  \
   TC_DES_CMAC_KDF || TC_DRBG_CTR_MODE_MASK(DF) || TC_ENABLE_AN10922)

/* SP 800-38B section 6.1, low byte of the reduction polynomial by block width. */
enum { TC_CMAC_RB_64 = 0x1b, TC_CMAC_RB_128 = 0x87 };

/* Big-endian GF(2^n) doubling (SP 800-38B). input and output may be the
 * same block. */
void tc_mac_gf_double(uint8_t* output, const uint8_t* input, size_t block_size, uint8_t reduction);
/* Byte-reversed doubling used by EAX' (ANSI C12.22): shifts toward higher
 * indexes and reduces into byte zero. */
void tc_mac_gf_double_reversed(uint8_t* output, const uint8_t* input, size_t block_size,
                               uint8_t reduction);

/* SP 800-38B subkeys: L = E_K(0), K1 = dbl(L), K2 = dbl(K1). reversed selects
 * tc_mac_gf_double_reversed. k2 may be NULL when only K1 is kept, since the
 * finalization derives K2 from K1 as needed. Failure wipes the outputs. */
TC_status tc_mac_derive_subkeys(const tc_block_cipher* cipher, uint8_t reduction, int reversed,
                                uint8_t* k1, uint8_t* k2);

/* The final-block subkey K1 with the doubling that derives K2 from it, so a
 * context stores one subkey. */
typedef struct {
  const uint8_t* k1;
  uint8_t reduction;
  uint8_t reversed;
} tc_mac_subkey;

/* The caller owns the chaining value and partial block. used is at most
 * block_size. retain_last keeps a complete final block for CMAC subkey
 * selection. */
TC_status tc_mac_cbc_block(const tc_block_cipher* cipher, uint8_t* mac, const uint8_t* block);
TC_status tc_mac_cbc_update(const tc_block_cipher* cipher, uint8_t* mac, uint8_t* block,
                            uint8_t* used, const uint8_t* data, size_t length, int retain_last);
TC_status tc_mac_cbc_pad(const tc_block_cipher* cipher, uint8_t* mac, uint8_t* block,
                         uint8_t* used);
/* Finish with K1 for a complete last block or dbl(K1) for a padded one. */
TC_status tc_mac_cmac_final(const tc_block_cipher* cipher, uint8_t* mac, uint8_t* block,
                            uint8_t used, const tc_mac_subkey* subkey, uint8_t* tag);

/* CMAC of the concatenated parts. The CBC chain starts from initial, which is
 * zero for SP 800-38B CMAC. EAX' starts from D or Q. Working state is local
 * and wiped. */
TC_status tc_mac_cmac_parts(const tc_block_cipher* cipher, const uint8_t* initial,
                            const TC_bytes* parts, size_t count, const tc_mac_subkey* subkey,
                            uint8_t* tag);

/* One-shot SP 800-38B CMAC of msg over a keyed cipher whose doubling uses
 * reduction. The tag is the leading tag.capacity bytes of T (section 6.2
 * step 7). tc_internal_tag_length_allowed with the block size as maximum
 * selects the lengths, and short_tag picks the entry point. The tag is
 * written last, so it may overlap msg, and every failure leaves it
 * unchanged. Subkeys and the full tag are wiped. */
TC_status tc_mac_cmac_oneshot(const tc_block_cipher* cipher, uint8_t reduction, TC_bytes msg,
                              TC_buffer tag, int short_tag);
/* Recompute a tag of tag.length bytes as above and compare it with
 * TC_ct_equal. Returns TC_OK, TC_MISMATCH or TC_ERROR. */
TC_status tc_mac_cmac_verify(const tc_block_cipher* cipher, uint8_t reduction, TC_bytes msg,
                             TC_bytes tag, int short_tag);
#endif
