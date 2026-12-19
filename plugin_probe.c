#include "plugin_probe.h"

#include "seader_i.h"
#include "plugin_loader.h"
#include "usb_sam_reader_fal/usb_sam_reader_interface.h"

#define SEADER_UHF_PLUGIN_PROBE_PATH APP_ASSETS_PATH("plugins/plugin_uhf.fal")
#define SEADER_WIEGAND_PLUGIN_PROBE_PATH APP_ASSETS_PATH("plugins/plugin_wiegand.fal")
#define SEADER_USB_CCID_PLUGIN_PROBE_PATH APP_ASSETS_PATH("plugins/plugin_usb_sam_reader.fal")

static void seader_plugin_probe_reason(char* reason, size_t reason_size, const char* text) {
    if(reason && reason_size > 0U) snprintf(reason, reason_size, "%s", text);
}

bool seader_plugin_probe(
    Seader* seader,
    SeaderPluginId plugin,
    char* reason,
    size_t reason_size) {
    furi_check(seader);
    PluginManager* manager = NULL;
    bool accepted = false;

    if(plugin == SeaderPluginUhf) {
        if(!seader_board_class_supports_uhf(seader->board_class)) {
            seader_plugin_probe_reason(reason, reason_size, "This board has no UHF interface");
            return false;
        }
        const SeaderPluginSpec spec = {
            UHF_PLUGIN_APP_ID, UHF_PLUGIN_API_VERSION, SEADER_UHF_PLUGIN_PROBE_PATH};
        const PluginUhf* entry = seader_plugin_load(&spec, &manager);
        if(entry && entry->probe) accepted = entry->probe(reason, reason_size);
    } else if(plugin == SeaderPluginWiegand) {
        const SeaderPluginSpec spec = {
            PLUGIN_APP_ID, PLUGIN_API_VERSION, SEADER_WIEGAND_PLUGIN_PROBE_PATH};
        const PluginWiegand* entry = seader_plugin_load(&spec, &manager);
        if(entry && entry->probe) accepted = entry->probe(reason, reason_size);
    } else if(plugin == SeaderPluginUsbCcid) {
        const SeaderPluginSpec spec = {USB_SAM_READER_PLUGIN_APP_ID,
                                       USB_SAM_READER_PLUGIN_API_VERSION,
                                       SEADER_USB_CCID_PLUGIN_PROBE_PATH};
        const PluginUsbSamReader* entry = seader_plugin_load(&spec, &manager);
        if(entry && entry->probe) accepted = entry->probe(reason, reason_size);
    }

    seader_plugin_unload(&manager);
    if(!accepted && (!reason || reason_size == 0U || reason[0] == '\0')) {
        seader_plugin_probe_reason(reason, reason_size, "Plugin could not be loaded");
    }
    return accepted;
}

