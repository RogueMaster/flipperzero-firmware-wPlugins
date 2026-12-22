/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* Profile rules of the facial image reader. */
#ifndef TC_PIV_OBJECT_RULES_INTERNAL_H_
#define TC_PIV_OBJECT_RULES_INTERNAL_H_
#include <tiny_crypto/piv_biometric.h>

#if TC_PIV_NEEDS_FACE
/* Lower bounds for an INCITS 385-2004 image block: expression (1 neutral,
 * at most 1 in every profile), image type (1 Full Frontal, at most 1) and
 * width in pixels. */
typedef struct {
  uint8_t expression_min;
  uint8_t image_type_min;
  uint16_t width_min;
} tc_piv_face_rules;

#endif
#endif
