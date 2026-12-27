// SPDX-License-Identifier: GPL-3.0-only
#include "mt_icons.h"

#include <meshtastic_icons.h>

const Icon* mt_icon_logo = &I_logo_16x10;
const Icon* mt_icon_chirpy = &I_chirpy_42x58;
const Icon* mt_icon_chirpy_small = &I_chirpy_small_34x46;
const Icon* mt_icon_chirpy_parts[MtChirpyPartCount] = {
    &I_chirpy_body_22x30,
    &I_chirpy_body_blink_22x30,
    &I_chirpy_body_happy_22x30,
    &I_chirpy_body_down_22x30,
    &I_chirpy_body_left_22x30,
    &I_chirpy_body_right_22x30,
    &I_chirpy_hand_left_10x16,
    &I_chirpy_hand_right_9x13,
    &I_chirpy_antenna_6x12,
};
