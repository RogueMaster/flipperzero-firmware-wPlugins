/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* TWIC facial image rules. */
#include <tiny_crypto/common.h>
#if TC_PIV_NEEDS_TWIC_FACE
#include "twic_card_objects_internal.h"

/* TWIC credentials carry Basic face records: any expression or image type
 * up to the PIV values, and any nonzero width. */
const tc_piv_face_rules tc_twic_face_rules = {0, 0, 1};

#endif
