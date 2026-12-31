#include "../metroflip_i.h"
#include <dolphin/dolphin.h>
#include "../api/metroflip/metroflip_api.h"

#define TAG "Metroflip:Scene:SupportedCards"

static const char* const supported_cards[] = {
    /* Calypso */
    "Navigo (Paris)",
    "Opus (Montreal)",
    "Rav-Kav (Israel)",
    "BIP GTT (Turin)",

    /* MIFARE Classic */
    "Bip! (Santiago)",
    "Charliecard (Boston)",
    "MetroMoney (Tbilisi)",
    "SmartRider (Perth)",
    "Troika (Moscow)",
    "RENFE Suma 10 (Spain)",
    "RENFE Regular (Spain)",
    "Santo Domingo (Dom. Rep.)",

    /* MIFARE DESFire */
    "Clipper (San Francisco)",
    "ITSO (United Kingdom)",
    "myki (Melbourne)",
    "Nol (Dubai)",
    "Opal (Sydney)",

    /* FeliCa */
    "Suica (Japan)",

    /* Other */
    "GoCard (Brisbane)",
    "Intertic (France)",
    "T-Mobilitat (Catalonia)",
    "TRT (Tianjin)",
};

static void metroflip_scene_supported_submenu_callback(void* context, uint32_t index) {
    UNUSED(context);
    UNUSED(index);
}

void metroflip_scene_supported_on_enter(void* context) {
    Metroflip* app = context;
    Submenu* submenu = app->submenu;

    dolphin_deed(DolphinDeedNfcReadSuccess);

    submenu_set_header(submenu, "Supported Cards");

    for(size_t i = 0; i < COUNT_OF(supported_cards); i++) {
        submenu_add_item(
            submenu, supported_cards[i], i, metroflip_scene_supported_submenu_callback, app);
    }

    view_dispatcher_switch_to_view(app->view_dispatcher, MetroflipViewSubmenu);
}

bool metroflip_scene_supported_on_event(void* context, SceneManagerEvent event) {
    Metroflip* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeBack) {
        scene_manager_search_and_switch_to_previous_scene(app->scene_manager, MetroflipSceneStart);
        consumed = true;
    }
    return consumed;
}

void metroflip_scene_supported_on_exit(void* context) {
    Metroflip* app = context;
    submenu_reset(app->submenu);
}
