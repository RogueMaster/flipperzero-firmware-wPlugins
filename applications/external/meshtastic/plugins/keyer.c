// SPDX-License-Identifier: GPL-3.0-only
// Keyer, as a plugin (mt_plugin.h).
#include "../src/mt_icons.h"
#include "../src/mt_plugin.h"
#include "../src/mt_view_keyer.h"

static void send(void* context, uint32_t to, uint8_t channel, const char* text) {
    const MtPluginHost* host = context;
    host->send_text(host->app, to, channel, text);
}

static void speed(void* context, uint8_t wpm) {
    const MtPluginHost* host = context;
    host->set_morse_wpm(host->app, wpm);
}

static void* plugin_alloc(const MtPluginHost* host) {
    mt_icon_logo = host->logo;
    mt_icon_chirpy = host->chirpy;
    for(int part = 0; part < MtChirpyPartCount; part++) {
        mt_icon_chirpy_parts[part] = host->chirpy_parts[part];
    }
    MtViewKeyer* view = mt_view_keyer_alloc(host->model);
    mt_view_keyer_set_send_callback(view, send, (void*)host);
    mt_view_keyer_set_speed_callback(view, speed, (void*)host);
    mt_view_keyer_set_target(view, host->to, host->channel, host->morse_wpm);
    return view;
}

static View* plugin_view(void* context) {
    return mt_view_keyer_get_view(context);
}

static void plugin_free(void* context) {
    mt_view_keyer_free(context);
}

static const MtPluginApi plugin_api = {
    .alloc = plugin_alloc,
    .get_view = plugin_view,
    .free = plugin_free,
    .tick = NULL,
};

MT_PLUGIN_DEFINE(mt_plugin_keyer_ep, plugin_api)
