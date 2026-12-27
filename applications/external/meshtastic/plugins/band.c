// SPDX-License-Identifier: GPL-3.0-only
// The band noise scan, as a plugin.
#include "../src/mt_icons.h"
#include "../src/mt_plugin.h"
#include "../src/mt_view_band.h"

typedef struct {
    const MtPluginHost* host;
    MtViewBand* band;
} MtBandPlugin;

static void mt_band_plugin_radio(void* context, bool scanning) {
    const MtPluginHost* host = context;
    host->subghz(host->app, scanning);
}

static void* mt_band_plugin_alloc(const MtPluginHost* host) {
    mt_icon_logo = host->logo;
    mt_icon_chirpy = host->chirpy;
    for(int part = 0; part < MtChirpyPartCount; part++) {
        mt_icon_chirpy_parts[part] = host->chirpy_parts[part];
    }
    MtBandPlugin* plugin = malloc(sizeof(MtBandPlugin));
    plugin->host = host;
    plugin->band = mt_view_band_alloc(host->model);
    mt_view_band_set_radio_callback(plugin->band, mt_band_plugin_radio, (void*)host);
    return plugin;
}

static View* mt_band_plugin_view(void* context) {
    MtBandPlugin* plugin = context;
    return mt_view_band_get_view(plugin->band);
}

static void mt_band_plugin_free(void* context) {
    MtBandPlugin* plugin = context;
    mt_view_band_free(plugin->band);
    free(plugin);
}

static const MtPluginApi mt_band_plugin_api = {
    .alloc = mt_band_plugin_alloc,
    .get_view = mt_band_plugin_view,
    .free = mt_band_plugin_free,
    .tick = NULL,
};

MT_PLUGIN_DEFINE(mt_plugin_band_ep, mt_band_plugin_api)
