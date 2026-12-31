#include "card_plugin.h"

#include <dolphin/dolphin.h>
#include <nfc/nfc_device.h>

static bool card_plugin_show(Metroflip* app, View* view) {
    if(app->protocol == NfcProtocolMfUltralight && card_plugin.show_paper_ticket) {
        return card_plugin.show_paper_ticket(
            view, nfc_device_get_data(app->nfc_device, NfcProtocolMfUltralight));
    }
    return card_plugin.show(view, nfc_device_get_data(app->nfc_device, card_plugin.protocol));
}

static void card_plugin_on_enter(Metroflip* app) {
    dolphin_deed(DolphinDeedNfcRead);

    View* view = metroflip_card_view_alloc(app);
    metroflip_card_view_set_title(view, card_plugin.title);
    if(card_plugin_show(app, view)) {
        if(app->data_loaded) {
            metroflip_card_view_set_delete(view, true);
        } else {
            metroflip_card_view_set_save(view, true);
        }
        metroflip_card_view_show(app);
    } else {
        if(app->protocol == NfcProtocolMfClassic) {
            app->keys_needed = !mf_classic_is_card_read(
                nfc_device_get_data(app->nfc_device, NfcProtocolMfClassic));
        }
        view_dispatcher_send_custom_event(app->view_dispatcher, MetroflipCustomEventWrongCard);
    }
}

static bool card_plugin_on_event(Metroflip* app, SceneManagerEvent event) {
    UNUSED(app);
    UNUSED(event);
    return false; // the parse scene takes care of the back button
}

static void card_plugin_on_exit(Metroflip* app) {
    popup_reset(app->popup);
}

const FlipperAppPluginDescriptor* card_plugin_ep(void) {
    static MetroflipPlugin plugin = {
        .plugin_on_enter = card_plugin_on_enter,
        .plugin_on_event = card_plugin_on_event,
        .plugin_on_exit = card_plugin_on_exit,
    };
    plugin.card_name = card_plugin.title;

    static const FlipperAppPluginDescriptor descriptor = {
        .appid = METROFLIP_SUPPORTED_CARD_PLUGIN_APP_ID,
        .ep_api_version = METROFLIP_SUPPORTED_CARD_PLUGIN_API_VERSION,
        .entry_point = &plugin,
    };
    return &descriptor;
}
