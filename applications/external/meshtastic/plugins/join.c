// SPDX-License-Identifier: GPL-3.0-only
// Join, as a plugin (mt_plugin.h).
#include "../src/mt_icons.h"
#include "../src/mt_plugin.h"
#include "../src/mt_view_chirpy.h"
#include "../src/mt_view_join.h"

static bool apply(void* context, const MtChannelPlan* plan) {
    const MtPluginHost* host = context;
    return host->apply_channels(host->app, plan);
}

static void* plugin_alloc(const MtPluginHost* host) {
    mt_icon_logo = host->logo;
    mt_icon_chirpy = host->chirpy;
    for(int part = 0; part < MtChirpyPartCount; part++) {
        mt_icon_chirpy_parts[part] = host->chirpy_parts[part];
    }
    mt_chirpy_mood_from = host->chirpy_mood;
    MtViewJoin* view = mt_view_join_alloc(host->model);
    mt_view_join_set_apply_callback(view, apply, (void*)host);
    return view;
}

static View* plugin_view(void* context) {
    return mt_view_join_get_view(context);
}

static void plugin_free(void* context) {
    mt_view_join_free(context);
}

static void plugin_tick(void* context) {
    mt_view_join_update(context);
}

static const MtPluginApi plugin_api = {
    .alloc = plugin_alloc,
    .get_view = plugin_view,
    .free = plugin_free,
    .tick = plugin_tick,
};

MT_PLUGIN_DEFINE(mt_plugin_join_ep, plugin_api)
