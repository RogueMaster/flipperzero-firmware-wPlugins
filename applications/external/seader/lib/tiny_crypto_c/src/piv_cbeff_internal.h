/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_PIV_CBEFF_INTERNAL_H_
#define TC_PIV_CBEFF_INTERNAL_H_
#include <tiny_crypto/piv_cbeff.h>

#if TC_PIV_NEEDS_CBEFF_READ
TC_TLV_result tc_piv_cbeff_read(TC_bytes encoded, TC_PIV_CBEFF* out);
#endif
#if TC_PIV_NEEDS_CBEFF_METADATA
TC_TLV_result tc_piv_cbeff_metadata_read(TC_bytes encoded, TC_PIV_CBEFF_metadata* out);
#endif
#if TC_PIV_NEEDS_CBEFF_FORMAT
TC_PIV_CBEFF_format tc_piv_cbeff_format_identify(const TC_PIV_CBEFF_metadata* metadata);
#endif
#endif
