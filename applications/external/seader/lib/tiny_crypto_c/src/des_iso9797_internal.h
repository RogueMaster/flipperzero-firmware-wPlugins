/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_DES_ISO9797_INTERNAL_H_
#define TC_DES_ISO9797_INTERNAL_H_
#include <tiny_crypto/des.h>

#if TC_DES_ISO9797_MASK
/* The raw entry points accept runtime parameters, so enforce the exact
 * algorithm, width, padding and operation selections at their boundary. */
typedef enum { TC_ISO9797_ONESHOT, TC_ISO9797_VERIFY, TC_ISO9797_STREAM } tc_iso9797_operation;

#define TC_ISO9797_DIRECTION(variant, operation)                                                   \
  ((operation) == TC_ISO9797_VERIFY   ? TC_DES_ISO9797_PAD_MASK(variant, VERIFY)                   \
   : (operation) == TC_ISO9797_STREAM ? TC_DES_ISO9797_PAD_MASK(variant, GENERATE_STREAM)          \
                                      : TC_DES_ISO9797_PAD_MASK(variant, GENERATE_ONESHOT))
static inline unsigned tc_des_iso9797_paddings(uint32_t algorithm, size_t key_bytes,
                                               tc_iso9797_operation operation)
{
  if (algorithm == TC_DES_ISO9797_ALG1) {
    if (key_bytes == TC_DES_KEYLEN_2KEY)
      return TC_ISO9797_DIRECTION(ALG1_TDEA2, operation);
    if (key_bytes == TC_DES_KEYLEN_3KEY)
      return TC_ISO9797_DIRECTION(ALG1_TDEA3, operation);
  }
  if (algorithm == TC_DES_ISO9797_ALG3 && key_bytes == TC_DES_KEYLEN_2KEY)
    return TC_ISO9797_DIRECTION(ALG3_TDEA2, operation);
  if (algorithm == TC_DES_ISO9797_ALG3_3KEY_EXTENSION && key_bytes == TC_DES_KEYLEN_3KEY)
    return TC_ISO9797_DIRECTION(ALG3_TDEA3, operation);
  return 0;
}

#undef TC_ISO9797_DIRECTION

static inline int tc_des_iso9797_selected(uint32_t algorithm, uint32_t padding, size_t key_bytes,
                                          tc_iso9797_operation operation)
{
  return padding <= TC_DES_ISO9797_PAD2 &&
         (tc_des_iso9797_paddings(algorithm, key_bytes, operation) & (1u << padding)) != 0;
}

#endif

static inline int tc_des_iso9797_tag_length(size_t length, int short_tag)
{
  return short_tag ? length >= 4 && length < TC_DES_BLOCKLEN : length == TC_DES_BLOCKLEN;
}
#endif
