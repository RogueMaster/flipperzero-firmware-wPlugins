// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
// flipper-doom: the RAM build's converter plugin (wadconv.h): the converter's
// screen (wadconv.c) and the converter (port/conv) together, loaded only to
// make FZDOOM.WAD from the player's doom1.wad on the Flipper itself.
#include <flipper_application/flipper_application.h>

#define WADCONV_IN_PLUGIN
#include "wadconv.c"

#include "../../conv/conv_core.c"
#include "../../conv/conv_fz.c"
#include "../../conv/conv_gfx.c"
#include "../../conv/conv_map.c"
#include "../../conv/conv_math.c"
#include "../../conv/conv_ui.c"

static const WadconvPluginApi api = {.make = wadconv_make};

static const FlipperAppPluginDescriptor descriptor = {
    .appid = WADCONV_PLUGIN_APPID,
    .ep_api_version = WADCONV_PLUGIN_API,
    .entry_point = &api,
};

const FlipperAppPluginDescriptor* real_doom_conv_ep(void) {
    return &descriptor;
}
