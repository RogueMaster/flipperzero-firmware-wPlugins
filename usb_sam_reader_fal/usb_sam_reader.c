#include "usb_sam_reader_interface.h"

#include "../usb_ccid_reader.h"

#include <flipper_application/flipper_application.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    UsbSamReaderIdentity identity;
    UsbSamReaderHost host;
    uint8_t command_scratch[SEADER_USB_SAM_MAX_APDU];
    uint32_t apdu_count;
    bool started;
} UsbSamReaderPluginContext;

static bool plugin_usb_sam_probe(char* reason, size_t reason_size) {
    static const uint8_t input[] = {0x00, 0xDA, 0x02, 0x63, 0x01, 0xA5};
    static const uint8_t expected[] = {0xA0, 0xDA, 0x02, 0x63, 0x00, 0x00, 0x01, 0xA5};
    uint8_t output[sizeof(expected)] = {0};
    uint16_t output_length =
        seader_usb_sam_normalize_command(output, sizeof(output), input, sizeof(input));
    bool accepted = output_length == sizeof(expected) &&
                    !memcmp(output, expected, sizeof(expected));
    if(reason && reason_size > 0U) {
        snprintf(reason, reason_size, "%s", accepted ? "Ready" : "APDU self-test failed");
    }
    return accepted;
}

static void plugin_usb_sam_get_atr(void* context, uint8_t* atr, uint16_t* atr_length) {
    UsbSamReaderPluginContext* plugin = context;
    if(plugin->host.get_atr) {
        plugin->host.get_atr(plugin->host.context, atr, atr_length);
    } else {
        *atr_length = 0;
    }
}

static bool plugin_usb_sam_transceive(
    void* context,
    const uint8_t* command,
    uint16_t command_length,
    uint8_t* response,
    uint16_t* response_length) {
    UsbSamReaderPluginContext* plugin = context;
    const SeaderUsbSamApduService service = {
        .context = plugin->host.context,
        .transceive = plugin->host.transceive,
    };
    bool result = seader_usb_sam_exchange(
        &service,
        command,
        command_length,
        response,
        SEADER_CCID_MAX_RESP,
        response_length,
        plugin->command_scratch,
        sizeof(plugin->command_scratch));
    plugin->apdu_count++;
    return result;
}

static void*
    plugin_usb_sam_alloc(const UsbSamReaderIdentity* identity, const UsbSamReaderHost* host) {
    if(!identity || !host || !host->transceive) return NULL;
    UsbSamReaderPluginContext* plugin = malloc(sizeof(UsbSamReaderPluginContext));
    if(!plugin) return NULL;
    memset(plugin, 0, sizeof(*plugin));
    plugin->identity = *identity;
    plugin->host = *host;
    return plugin;
}

static bool plugin_usb_sam_start(void* plugin_context) {
    UsbSamReaderPluginContext* plugin = plugin_context;
    if(!plugin || plugin->started) return false;

    const SeaderCcidReaderConfig config = {
        .vid = plugin->identity.vid,
        .pid = plugin->identity.pid,
        .manuf = plugin->identity.manufacturer,
        .product = plugin->identity.product,
        .get_atr = plugin_usb_sam_get_atr,
        .xfr = plugin_usb_sam_transceive,
        .ctx = plugin,
    };
    plugin->started = seader_usb_ccid_reader_start(&config);
    return plugin->started;
}

static void plugin_usb_sam_stop(void* plugin_context) {
    UsbSamReaderPluginContext* plugin = plugin_context;
    if(!plugin || !plugin->started) return;
    seader_usb_ccid_reader_stop();
    plugin->started = false;
}

static void plugin_usb_sam_free(void* plugin_context) {
    UsbSamReaderPluginContext* plugin = plugin_context;
    if(!plugin) return;
    plugin_usb_sam_stop(plugin);
    memset(plugin, 0, sizeof(*plugin));
    free(plugin);
}

static void plugin_usb_sam_get_stats(const void* plugin_context, UsbSamReaderStats* stats) {
    if(!stats) return;
    memset(stats, 0, sizeof(*stats));
    const UsbSamReaderPluginContext* plugin = plugin_context;
    if(!plugin) return;

    uint8_t last_command = 0;
    stats->apdu_count = plugin->apdu_count;
    seader_usb_ccid_reader_stats(&last_command, &stats->ccid_count);
    stats->last_command = seader_usb_ccid_cmd_name(last_command);
    seader_usb_ccid_reader_debug(&stats->atr_length, &stats->last_usb_write);
}

static const PluginUsbSamReader plugin_usb_sam_reader = {
    .name = "USB SAM Reader",
    .probe = plugin_usb_sam_probe,
    .alloc = plugin_usb_sam_alloc,
    .start = plugin_usb_sam_start,
    .stop = plugin_usb_sam_stop,
    .free = plugin_usb_sam_free,
    .get_stats = plugin_usb_sam_get_stats,
};

static const FlipperAppPluginDescriptor plugin_usb_sam_reader_descriptor = {
    .appid = USB_SAM_READER_PLUGIN_APP_ID,
    .ep_api_version = USB_SAM_READER_PLUGIN_API_VERSION,
    .entry_point = &plugin_usb_sam_reader,
};

const FlipperAppPluginDescriptor* plugin_usb_sam_reader_ep(void) {
    return &plugin_usb_sam_reader_descriptor;
}
