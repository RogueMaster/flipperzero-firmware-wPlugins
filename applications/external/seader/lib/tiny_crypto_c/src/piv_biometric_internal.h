/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_PIV_BIOMETRIC_INTERNAL_H_
#define TC_PIV_BIOMETRIC_INTERNAL_H_
#include <tiny_crypto/piv_biometric.h>

#if TC_PIV_NEEDS_FINGERPRINT
TC_TLV_result tc_piv_fingerprint_read(TC_bytes input, TC_PIV_fingerprint_record* out);
#endif
#if TC_PIV_NEEDS_FACE
TC_TLV_result tc_piv_face_read(TC_bytes input, TC_PIV_face_profile profile,
                               TC_PIV_face_record* out);
#endif
#endif
