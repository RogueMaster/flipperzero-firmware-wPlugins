/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_SSKDF_INTERNAL_H
#define TC_SSKDF_INTERNAL_H

#include <tiny_crypto/sskdf.h>

/* PIV secure messaging uses the same derivation with or without the public
 * one-step KDF API. Compile one symbol per required digest. */
#define TC_SSKDF_BUILD_SHA256 (TC_SSKDF_PUBLIC(SHA256) || TC_PIV_SM_HAS_CS2)
#define TC_SSKDF_BUILD_SHA384 (TC_SSKDF_PUBLIC(SHA384) || TC_PIV_SM_HAS_CS7)

#if TC_SSKDF_PUBLIC(SHA256)
#define tc_sskdf_sha256 TC_SSKDF_SHA256
#elif TC_SSKDF_BUILD_SHA256
TC_status tc_sskdf_sha256(TC_bytes z, const TC_bytes* info, size_t count, TC_buffer output);
#endif

#if TC_SSKDF_PUBLIC(SHA384)
#define tc_sskdf_sha384 TC_SSKDF_SHA384
#elif TC_SSKDF_BUILD_SHA384
TC_status tc_sskdf_sha384(TC_bytes z, const TC_bytes* info, size_t count, TC_buffer output);
#endif

#endif
