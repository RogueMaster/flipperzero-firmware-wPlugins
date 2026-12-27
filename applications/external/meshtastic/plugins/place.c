// SPDX-License-Identifier: GPL-3.0-only
// Place, as a plugin (mt_plugin.h).
#include "../src/mt_icons.h"
#include "../src/mt_plugin.h"
#include "../src/mt_view_chirpy.h"
#include "../src/mt_view_place.h"

static void set(void* context, int32_t lat_i, int32_t lon_i, const int32_t* alt_m) {
    const MtPluginHost* host = context;
    host->set_position(host->app, lat_i, lon_i, alt_m);
}

static void* plugin_alloc(const MtPluginHost* host) {
    mt_icon_logo = host->logo;
    mt_icon_chirpy = host->chirpy;
    for(int part = 0; part < MtChirpyPartCount; part++) {
        mt_icon_chirpy_parts[part] = host->chirpy_parts[part];
    }
    mt_chirpy_mood_from = host->chirpy_mood;
    MtViewPlace* view = mt_view_place_alloc(host->model);
    mt_view_place_set_set_callback(view, set, (void*)host);
    return view;
}

static View* plugin_view(void* context) {
    return mt_view_place_get_view(context);
}

static void plugin_free(void* context) {
    mt_view_place_free(context);
}

static void plugin_tick(void* context) {
    mt_view_place_update(context);
}

static const MtPluginApi plugin_api = {
    .alloc = plugin_alloc,
    .get_view = plugin_view,
    .free = plugin_free,
    .tick = plugin_tick,
};

MT_PLUGIN_DEFINE(mt_plugin_place_ep, plugin_api)
