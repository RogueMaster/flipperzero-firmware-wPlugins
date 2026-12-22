/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_PIV_SECURITY_INTERNAL_H_
#define TC_PIV_SECURITY_INTERNAL_H_
#include <tiny_crypto/piv_security.h>

#if TC_PIV_NEEDS_SECURITY
TC_TLV_result tc_piv_security_read(TC_bytes encoded, TC_PIV_security_encoding encoding,
                                   TC_PIV_security_object* out);
TC_TLV_result tc_piv_security_group_find(const TC_PIV_security_object* object, uint16_t container,
                                         unsigned* number);
#if TC_PIV_ENABLE_SECURITY || TC_ENABLE_PIV_CARD_CHECK
typedef struct {
  uint8_t group;
  uint16_t container;
} tc_piv_security_mapping_entry;

/* Read a zero-based record in card order from a validated BA value.
 * Checks the bounds and changes entry only on success. */
TC_TLV_result tc_piv_security_mapping_at(TC_bytes mapping, size_t index,
                                         tc_piv_security_mapping_entry* entry);
#endif
#endif
#endif
