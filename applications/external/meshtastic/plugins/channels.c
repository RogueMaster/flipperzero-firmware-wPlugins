// SPDX-License-Identifier: GPL-3.0-only
// The channels page, as a plugin (mt_plugin.h): loaded when it is paged to.
#include "../src/mt_icons.h"
#include "../src/mt_plugin.h"
#include "../src/mt_view_channels.h"
#include "../src/mt_view_chirpy.h"

static const MtPluginHost* channels_host; // for plugin_free, which is given only the view

// What it opens goes through the app, which does it once this plugin's code is no longer
// running: opening another plugin unloads this one.
static void page(void* context, int8_t direction) {
    const MtPluginHost* host = context;
    host->page(host->app, direction);
}

static void join(void* context) {
    const MtPluginHost* host = context;
    host->open(host->app, "meshtastic_join");
}

static void share(void* context) {
    const MtPluginHost* host = context;
    host->open(host->app, "meshtastic_share");
}

static void scan(void* context) {
    const MtPluginHost* host = context;
    host->open(host->app, "meshtastic_band");
}

static void compose(void* context, uint32_t to, uint8_t channel) {
    const MtPluginHost* host = context;
    host->compose(host->app, to, channel);
}

static void* plugin_alloc(const MtPluginHost* host) {
    mt_icon_logo = host->logo;
    mt_icon_chirpy = host->chirpy;
    for(int part = 0; part < MtChirpyPartCount; part++) {
        mt_icon_chirpy_parts[part] = host->chirpy_parts[part];
    }
    mt_chirpy_mood_from = host->chirpy_mood;
    MtViewChannels* view = mt_view_channels_alloc(host->model);
    mt_view_channels_set_page_callback(view, page, (void*)host);
    mt_view_channels_set_join_callback(view, join, (void*)host);
    mt_view_channels_set_share_callback(view, share, (void*)host);
    mt_view_channels_set_scan_callback(view, scan, (void*)host);
    mt_view_channels_set_compose_callback(view, compose, (void*)host);
    if(*host->channels_cursor != UINT16_MAX) {
        mt_view_channels_set_cursor(view, *host->channels_cursor);
    }
    channels_host = host;
    return view;
}

static View* plugin_view(void* context) {
    return mt_view_channels_get_view(context);
}

static void plugin_free(void* context) {
    *channels_host->channels_cursor = mt_view_channels_get_cursor(context);
    mt_view_channels_free(context);
}

static void plugin_tick(void* context) {
    mt_view_channels_update(context);
}

static const MtPluginApi plugin_api = {
    .alloc = plugin_alloc,
    .get_view = plugin_view,
    .free = plugin_free,
    .tick = plugin_tick,
};

MT_PLUGIN_DEFINE(mt_plugin_channels_ep, plugin_api)
