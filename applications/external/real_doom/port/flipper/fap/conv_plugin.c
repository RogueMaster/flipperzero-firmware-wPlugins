// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
// flipper-doom: the converter's plugin (conv_plugin.h): port/conv built in.
#include <flipper_application/flipper_application.h>

#include "conv_plugin.h"

#include "../../conv/conv_core.c"
#include "../../conv/conv_fz.c"
#include "../../conv/conv_gfx.c"
#include "../../conv/conv_map.c"
#include "../../conv/conv_math.c"
#include "../../conv/conv_ui.c"

static const ConvPluginApi api = {.run = fzconv_run};

static const FlipperAppPluginDescriptor descriptor = {
    .appid = CONV_PLUGIN_APPID,
    .ep_api_version = CONV_PLUGIN_API,
    .entry_point = &api,
};

const FlipperAppPluginDescriptor* real_doom_full_conv_ep(void) {
    return &descriptor;
}
