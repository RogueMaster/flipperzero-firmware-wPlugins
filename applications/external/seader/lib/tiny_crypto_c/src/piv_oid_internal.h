/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_PIV_OID_INTERNAL_H_
#define TC_PIV_OID_INTERNAL_H_
#include <tiny_crypto/piv_oid.h>

#if TC_CMS_NEEDS_ATTRIBUTES
/* Classify a validated OID in the PIV namespace shared across profiles. */
TC_PIV_oid tc_piv_shared_oid_identify(TC_bytes oid);
#endif

TC_PIV_oid tc_piv_oid_identify(TC_bytes oid, TC_PIV_oid_profile profile);

/* Borrow the encoded id-fpki-common-piv-contentSigning OID contents,
 * excluding the ASN.1 tag and length. The span has static storage. */
const TC_bytes* tc_piv_content_signing_policy_oid(void);

/* Borrow the two encoded PIV-I content-signing policy OIDs:
 * [0] Federal Bridge, production .3.20 or CITE .48.80
 * [1] Federal Common Policy, production .3.47 or CITE .48.85
 * Return two static entries and set *count to 2. */
const TC_bytes* tc_pivi_content_signing_policy_oids(size_t* count);

#endif
