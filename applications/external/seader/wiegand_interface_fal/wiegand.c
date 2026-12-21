#include "interface.h"

#include "../wiegand_logic.h"

#include <flipper_application/flipper_application.h>
#include <stdio.h>

#define SEADER_WIEGAND_DESCRIPTION_MAX 64U

static int wiegand_format_count(uint8_t bit_length, uint64_t bits) {
    return (int)seader_wiegand_match_count(bit_length, bits);
}

static void wiegand_format_description(
    uint8_t bit_length,
    uint64_t bits,
    size_t index,
    FuriString* description) {
    furi_string_reset(description);
    char text[SEADER_WIEGAND_DESCRIPTION_MAX];
    if(seader_wiegand_describe_match(bit_length, bits, index, text, sizeof(text))) {
        furi_string_set_str(description, text);
    }
}

static bool wiegand_probe(char* reason, size_t reason_size) {
    // 37 bit value with valid parity for two formats; test_wiegand_plugin.c uses the same
    const bool accepted = seader_wiegand_match_count(37U, 0x1000100002ULL) == 2U;
    if(reason && reason_size > 0U) {
        snprintf(reason, reason_size, "%s", accepted ? "Ready" : "Format self-test failed");
    }
    return accepted;
}

static const PluginWiegand plugin_wiegand = {
    .name = "Plugin Wiegand",
    .probe = wiegand_probe,
    .count = wiegand_format_count,
    .description = wiegand_format_description,
};

static const FlipperAppPluginDescriptor plugin_wiegand_descriptor = {
    .appid = PLUGIN_APP_ID,
    .ep_api_version = PLUGIN_API_VERSION,
    .entry_point = &plugin_wiegand,
};

const FlipperAppPluginDescriptor* plugin_wiegand_ep(void) {
    return &plugin_wiegand_descriptor;
}
