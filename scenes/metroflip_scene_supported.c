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
    "Carta Mobile (Pisa)",
    "CTS (Strasbourg)",
    "Envibus (Sophia Antipolis)",
    "Fluo Grand Est (Reims)",
    "KorriGo (Brittany)",
    "Lignes d'Azur (Nice)",
    "Lisboa Viva (Lisbon)",
    "MOBIB (Brussels)",
    "Mov. Integrada (Mexico)",
    "OuRA (Grenoble)",
    "Pass Pass (Lille)",
    "TaM (Montpellier)",
    "TAO (Orleans)",
    "TCL (Lyon)",
    "Tisseo Pastel (Toulouse)",
    "TransGironde (Bordeaux)",
    "Venezia Unica (Venice)",

    /* MIFARE Classic */
    "Bip! (Santiago)",
    "Charliecard (Boston)",
    "MetroMoney (Tbilisi)",
    "SmartRider (Perth)",
    "Troika (Moscow)",
    "RENFE Suma 10 (Spain)",
    "RENFE Regular (Spain)",
    "Santo Domingo (D. Rep.)",
    "Bilhete Unico (Sao Paulo)",
    "Bonobus (Cadiz)",
    "City Card (Warsaw)",
    "Gautrain (South Africa)",
    "Kazan (Russia)",
    "METRO Q (Houston)",
    "Moscow Social Card",
    "OV-chipkaart (Netherl.)",
    "Oyster, first type (London)",
    "Podorozhnik (Petersburg)",
    "RicaricaMi (Milan)",
    "Suburban Trains (Russia)",
    "Touch 'n Go (Malaysia)",
    "Two Cities (Russia)",
    "Umarsh (10 cities, Russia)",
    "Zolotaya Korona (Russia)",

    /* MIFARE DESFire */
    "Clipper (San Francisco)",
    "ITSO (United Kingdom)",
    "myki (Melbourne)",
    "Nol (Dubai)",
    "Opal (Sydney)",
    "Hafilat (Abu Dhabi)",
    "HSL (Helsinki)",
    "metroCARD (Adelaide)",
    "ORCA, old type (Seattle)",
    "Waltti (Finland)",

    /* MIFARE DESFire, only the number can be read */
    "AT HOP (number)",
    "Breeze Card (number)",
    "Compass Card (number)",
    "HOLO (number)",
    "Hop Fastpass (number)",
    "Istanbulkart (number)",
    "Nortic (number)",
    "PRESTO (number)",

    /* FeliCa */
    "Suica (Japan)",
    "Kartu Multi Trip (Jakarta)",
    "MRT (Jakarta)",

    /* Cards with a processor */
    "T-Money (South Korea)",
    "Cashbee (South Korea)",
    "MOIBA, K-Cash (Korea)",
    "NAMANE (South Korea)",
    "Snapper (Wellington)",
    "U-Money (Ulaanbaatar)",
    "T-Union (China)",
    "Beijing (China)",
    "City Union (Shanghai etc.)",
    "Lingnan Pass (Guangdong)",
    "Macau Pass",
    "Shenzhen Tong (China)",
    "Suzhou Tong (China)",
    "Tianfu Tong (Chengdu)",
    "Wuhan Tong (China)",
    "EZ-Link (Singapore)",
    "NETS (Singapore)",
    "Astana Card (number)",

    /* Paper tickets */
    "Clipper Ticket",
    "Compass Ticket (Canada)",
    "HSL Ticket (Helsinki)",
    "Moscow Tickets",
    "Pisa Ticket",
    "Venezia Ticket",
    "Ventra Ticket (Chicago)",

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
