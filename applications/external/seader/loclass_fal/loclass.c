#include "loclass_interface.h"

#include <flipper_application/flipper_application.h>
#include <optimized_cipher.h>

static void plugin_loclass_diversify_standard(
    const uint8_t csn[8],
    const uint8_t key[8],
    uint8_t result[8]) {
    loclass_iclass_calc_div_key(csn, key, result, false);
}

static void plugin_loclass_tag_mac(
    uint8_t challenge[12],
    const uint8_t diversified_key[8],
    uint8_t mac[4]) {
    loclass_opt_doTagMAC(challenge, diversified_key, mac);
}

static const PluginLoclass plugin_loclass = {
    .diversify_standard = plugin_loclass_diversify_standard,
    .tag_mac = plugin_loclass_tag_mac,
};

static const FlipperAppPluginDescriptor plugin_loclass_descriptor = {
    .appid = LOCLASS_PLUGIN_APP_ID,
    .ep_api_version = LOCLASS_PLUGIN_API_VERSION,
    .entry_point = &plugin_loclass,
};

const FlipperAppPluginDescriptor* plugin_loclass_ep(void) {
    return &plugin_loclass_descriptor;
}
