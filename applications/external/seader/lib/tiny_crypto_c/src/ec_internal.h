/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_EC_INTERNAL_H_
#define TC_EC_INTERNAL_H_
#include <tiny_crypto/ec.h>

#if TC_SCP_ENABLE_11
size_t tc_ec_scp11_coordinate_bytes(TC_EC_curve curve);
#endif

#if TC_EC_CVC_VALIDATE_MASK
size_t tc_ec_cvc_coordinate_bytes(TC_EC_curve curve);
TC_EC_result tc_ec_cvc_validate_public_key(TC_EC_curve curve, TC_bytes public_key,
                                           TC_EC_workspace* workspace);
#endif
#endif
