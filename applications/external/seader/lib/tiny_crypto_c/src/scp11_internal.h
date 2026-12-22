/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */

#ifndef TC_SCP11_INTERNAL_H
#define TC_SCP11_INTERNAL_H

#include <tiny_crypto/scp.h>

TC_SCP_result tc_scp11_x509_extension_parse(TC_bytes oid, int critical, TC_bytes value,
                                            TC_SCP11_x509_extension* out, size_t* work);

static inline int tc_scp11_variant_enabled(TC_SCP11_variant variant)
{
  return (TC_SCP11_ENABLE_A && variant == TC_SCP11_A) ||
         (TC_SCP11_ENABLE_B && variant == TC_SCP11_B) ||
         (TC_SCP11_ENABLE_C && variant == TC_SCP11_C);
}

static inline int tc_scp11_role_enabled(TC_SCP_role role)
{
  return (TC_SCP11_ENABLE_HOST && role == TC_SCP_ROLE_HOST) ||
         (TC_SCP11_ENABLE_CARD && role == TC_SCP_ROLE_CARD);
}

#endif
