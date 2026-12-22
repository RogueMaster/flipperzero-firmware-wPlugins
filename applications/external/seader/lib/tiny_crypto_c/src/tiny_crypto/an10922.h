/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* AN10922 key diversification: one card key per master key and card.
 * Standards: NXP AN10922 Symmetric key diversifications rev. 2.2, over
 * SP 800-38B CMAC.
 * Configuration: TC_ENABLE_AN10922 with TC_AN10922_ENABLE_AES128,
 * TC_AN10922_ENABLE_TDEA2 or TC_AN10922_ENABLE_TDEA3.
 * Work: every function charges no work budget.
 * Contracts: docs/api.md. Guide: docs/an10922.md. */
#ifndef TINY_CRYPTO_AN10922_H_
#define TINY_CRYPTO_AN10922_H_
#include <tiny_crypto/common.h>

#if TC_ENABLE_AN10922
#ifdef __cplusplus
extern "C" {
#endif

/** The cipher of the master key, which is also the cipher of the derived key.
 * An algorithm whose cipher is compiled out returns TC_ERROR. */
typedef enum {
  TC_AN10922_AES128 = 1,    /* 16-byte master and derived keys. */
  TC_AN10922_TDEA_2KEY = 2, /* 16-byte master and derived keys. */
  TC_AN10922_TDEA_3KEY = 3  /* 24-byte master and derived keys. */
} TC_AN10922_algorithm;

#define TC_AN10922_AES128_KEYLEN 16
#define TC_AN10922_TDEA_2KEY_KEYLEN 16
#define TC_AN10922_TDEA_3KEY_KEYLEN 24
/* Longest diversification input of each cipher. */
#define TC_AN10922_AES128_INPUT_MAX 31
#define TC_AN10922_TDEA_INPUT_MAX 15

/** Derive a card key from master_key and the diversification input, which
 * the application builds from the card UID, application identifier and
 * system identifier (AN10922 section 2.1). Each part of the derived key is
 * CMAC over a constant byte, input and 0x80 padding to two blocks, with K2
 * on a padded final block and K1 otherwise. The constant is 0x01 for AES,
 * 0x21 and 0x22 for two-key TDEA, and 0x31 to 0x33 for three-key TDEA. The
 * first 8 TDEA bytes take their parity bits from master_key, so the card
 * reports the same key version.
 * master_key is TC_AN10922_<algorithm>_KEYLEN bytes. input is 1 to
 * TC_AN10922_AES128_INPUT_MAX or TC_AN10922_TDEA_INPUT_MAX bytes. key
 * receives exactly TC_AN10922_<algorithm>_KEYLEN bytes and must be disjoint
 * from master_key and input. Returns TC_OK, or TC_ERROR with key unchanged
 * for an unknown or compiled-out algorithm, a NULL argument, a wrong key or
 * input length, a key capacity below the derived length, an overlap, a
 * TDEA master key refused under TC_DES_REJECT_WEAK_KEYS, or a cipher
 * failure. Working state is wiped. */
TC_status TC_AN10922_diversify(TC_AN10922_algorithm algorithm, TC_bytes master_key, TC_bytes input,
                               TC_buffer key);

#ifdef __cplusplus
}
#endif
#endif /* TC_ENABLE_AN10922 */

#endif /* TINY_CRYPTO_AN10922_H_ */
