#include "bitchat_plugins.h"
#include "../crypto/inflate_tiny.h"

#include <flipper_application/flipper_application.h>

static const BitchatInflateApi k_bitchat_inflate_api = {
    .size = sizeof(BitchatInflateApi),
    .inflate_exact = bc_inflate_exact,
};

static const FlipperAppPluginDescriptor k_bitchat_inflate_descriptor = {
    .appid = BITCHAT_INFLATE_PLUGIN_ID,
    .ep_api_version = BITCHAT_INFLATE_PLUGIN_API,
    .entry_point = &k_bitchat_inflate_api,
};

const FlipperAppPluginDescriptor* bitchat_inflate_plugin_ep(void) {
    return &k_bitchat_inflate_descriptor;
}
