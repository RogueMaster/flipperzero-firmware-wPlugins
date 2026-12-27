// SPDX-License-Identifier: GPL-3.0-only
// In a plugin: the app's pictures, set from MtPluginHost as it loads.
#include "../src/mt_icons.h"

#include <stddef.h>

const Icon* mt_icon_logo = NULL;
const Icon* mt_icon_chirpy = NULL;
const Icon* mt_icon_chirpy_parts[MtChirpyPartCount] = {NULL};
