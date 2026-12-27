// SPDX-License-Identifier: GPL-3.0-only
// A traceroute's screen, as a plugin (mt_plugin.h): the app asks the radio, then loads it.
#include "../src/mt_icons.h"
#include "../src/mt_plugin.h"
#include "../src/mt_view_chirpy.h"
#include "../src/mt_view_trace.h"

static void* plugin_alloc(const MtPluginHost* host) {
    mt_icon_logo = host->logo;
    mt_icon_chirpy = host->chirpy;
    for(int part = 0; part < MtChirpyPartCount; part++) {
        mt_icon_chirpy_parts[part] = host->chirpy_parts[part];
    }
    mt_chirpy_mood_from = host->chirpy_mood;
    return mt_view_trace_alloc(host->model);
}

static View* plugin_view(void* context) {
    return mt_view_trace_get_view(context);
}

static void plugin_free(void* context) {
    mt_view_trace_free(context);
}

static void plugin_tick(void* context) {
    mt_view_trace_update(context); // the answer comes across the mesh; Chirpy waits
}

static const MtPluginApi plugin_api = {
    .alloc = plugin_alloc,
    .get_view = plugin_view,
    .free = plugin_free,
    .tick = plugin_tick,
};

MT_PLUGIN_DEFINE(mt_plugin_trace_ep, plugin_api)
