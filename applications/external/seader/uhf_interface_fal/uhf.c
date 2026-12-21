#include "uhf_interface.h"
#include "../uhf_sam_bridge.h"

#include <flipper_application/flipper_application.h>
#include <stdio.h>

static bool plugin_uhf_probe(char* reason, size_t reason_size) {
    SeaderUhf* uhf = seader_uhf_alloc();
    bool accepted = uhf && seader_uhf_begin(uhf) && seader_uhf_is_available(uhf);
    if(uhf) {
        seader_uhf_end(uhf);
        seader_uhf_free(uhf);
    }
    if(reason && reason_size > 0U) {
        snprintf(reason, reason_size, "%s", accepted ? "Ready" : "UHF module did not respond");
    }
    return accepted;
}

static void* plugin_uhf_alloc(void) {
    return seader_uhf_alloc();
}

static void plugin_uhf_free(void* plugin_ctx) {
    seader_uhf_free(plugin_ctx);
}

static bool plugin_uhf_begin(void* plugin_ctx) {
    return seader_uhf_begin(plugin_ctx);
}

static void plugin_uhf_end(void* plugin_ctx) {
    seader_uhf_end(plugin_ctx);
}

static bool plugin_uhf_set_radio_settings(void* plugin_ctx, const SeaderUhfSettings* settings) {
    return seader_uhf_set_radio_settings(plugin_ctx, settings);
}

static void plugin_uhf_request_stop(void* plugin_ctx, bool stop) {
    seader_uhf_request_stop(plugin_ctx, stop);
}

static void plugin_uhf_set_progress_callback(
    void* plugin_ctx,
    SeaderUhfProgressCallback callback,
    void* context) {
    seader_uhf_set_progress_callback(plugin_ctx, callback, context);
}

static bool plugin_uhf_relock_pending(const void* plugin_ctx) {
    return seader_uhf_relock_pending(plugin_ctx);
}

static SeaderUhfError plugin_uhf_get_last_error(const void* plugin_ctx) {
    return seader_uhf_get_last_error(plugin_ctx);
}

static uint16_t plugin_uhf_get_last_qt_control(const void* plugin_ctx) {
    return seader_uhf_get_last_qt_control(plugin_ctx);
}

static bool plugin_uhf_is_available(const void* plugin_ctx) {
    return seader_uhf_is_available(plugin_ctx);
}

static const SeaderUhfModuleProfile* plugin_uhf_get_profile(const void* plugin_ctx) {
    return seader_uhf_get_profile(plugin_ctx);
}

static const SeaderUhfTagSnapshot* plugin_uhf_get_snapshot(const void* plugin_ctx) {
    return seader_uhf_get_snapshot(plugin_ctx);
}

static const char* plugin_uhf_get_hw_version(const void* plugin_ctx) {
    return seader_uhf_get_hw_version(plugin_ctx);
}

static const char* plugin_uhf_get_sw_version(const void* plugin_ctx) {
    return seader_uhf_get_sw_version(plugin_ctx);
}

static const uint8_t* plugin_uhf_get_version_raw(const void* plugin_ctx, size_t* version_len) {
    return seader_uhf_get_version_raw(plugin_ctx, version_len);
}

static SeaderUhfScanResult plugin_uhf_inventory_tag(void* plugin_ctx, uint8_t supported_families) {
    return seader_uhf_inventory_tag(plugin_ctx, supported_families);
}

static bool plugin_uhf_set_access_password(void* plugin_ctx, const uint8_t* key, size_t key_len) {
    return seader_uhf_set_access_password(plugin_ctx, key, key_len);
}

static bool plugin_uhf_read_private_data(void* plugin_ctx) {
    return seader_uhf_read_private_data(plugin_ctx);
}

static bool plugin_uhf_relock_only(void* plugin_ctx) {
    return seader_uhf_relock_only(plugin_ctx);
}

static const PluginUhf plugin_uhf = {
    .name = "Plugin UHF",
#ifdef SEADER_USB_TEST_MODE
    .set_test_transport = seader_uhf_uart_set_test_transport,
#endif
    .probe = plugin_uhf_probe,
    .alloc = plugin_uhf_alloc,
    .free = plugin_uhf_free,
    .begin = plugin_uhf_begin,
    .end = plugin_uhf_end,
    .set_radio_settings = plugin_uhf_set_radio_settings,
    .request_stop = plugin_uhf_request_stop,
    .set_progress_callback = plugin_uhf_set_progress_callback,
    .relock_pending = plugin_uhf_relock_pending,
    .get_last_error = plugin_uhf_get_last_error,
    .get_last_qt_control = plugin_uhf_get_last_qt_control,
    .is_available = plugin_uhf_is_available,
    .get_profile = plugin_uhf_get_profile,
    .get_snapshot = plugin_uhf_get_snapshot,
    .get_hw_version = plugin_uhf_get_hw_version,
    .get_sw_version = plugin_uhf_get_sw_version,
    .get_version_raw = plugin_uhf_get_version_raw,
    .inventory_tag = plugin_uhf_inventory_tag,
    .set_access_password = plugin_uhf_set_access_password,
    .read_private_data = plugin_uhf_read_private_data,
    .relock_only = plugin_uhf_relock_only,
    .try_routed_apdu = seader_uhf_plugin_try_routed_apdu,
};

static const FlipperAppPluginDescriptor plugin_uhf_descriptor = {
    .appid = UHF_PLUGIN_APP_ID,
    .ep_api_version = UHF_PLUGIN_API_VERSION,
    .entry_point = &plugin_uhf,
};

const FlipperAppPluginDescriptor* plugin_uhf_ep(void) {
    return &plugin_uhf_descriptor;
}
