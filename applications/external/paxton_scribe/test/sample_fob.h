#pragma once

#include "../paxton_fob.h"

// The Net2 card from the Proxmark3 project's trace lf_ht2_pwd_sniff, number 69278870
static const PaxtonFob sample_fob = {
    {0xCE129911, 0xBDF5E846, 0x20F04F4E, 0x06F907C2, 0xB6447420, 0x3C3F0006, 0x006008CA, 0x96000010},
    PAXTON_ALL_PAGES};
