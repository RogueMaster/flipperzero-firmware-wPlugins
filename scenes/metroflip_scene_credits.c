#include "../metroflip_i.h"
#include <dolphin/dolphin.h>
#include "../api/metroflip/metroflip_api.h"

#define TAG "Metroflip:Scene:Credits"

static const char credits_text[] =
    "\e#Credits:\n\n"
    "Created by luu176\n"
    "Inspired by Metrodroid\n\n"
    "Special Thanks:\nWillyJL\n\n"
    "Info Slaves:\nequipter, TheDingo8MyBaby\nry4000, WillyJL\n\n"
    "\e#Parser Credits:\n\n"
    "BIP GTT Parser:\nfilippo-ferrando\n\n"
    "Santo Domingo Data:\nDIVIADAR\n\n"
    "Bip! Parser:\nrbasoalto, gornekich\n\n"
    "CharlieCard Parser:\nzacharyweiss\n\n"
    "Clipper Parser:\nke6jjj\n\n"
    "ITSO Parser:\ngsp8181, hedger, gornekich\n\n"
    "Go Card Parser:\nluu176\n\n"
    "Intertic Parser:\nluu176, gentilkiwi\n\n"
    "Metromoney Parser:\nLeptopt1los\n\n"
    "myki Parser:\ngornekich\n\n"
    "Navigo Parser:\nluu176, DocSystem\n\n"
    "nol Parser:\nzinongli\n\n"
    "Octopus Parser:\nzinongli\n\n"
    "Opal Parser:\ngornekich\n\n"
    "Opus Parser:\nDocSystem\n\n"
    "Rav-Kav Parser:\nluu176\n\n"
    "RENFE Parser:\nBocamoCM\n\n"
    "SmartRider Parser:\nluu176\n\n"
    "Suica Parser:\nzinongli\n\n"
    "T-Mobilitat Parser:\nluu176\n\n"
    "T-Money Parser:\nJustus Perlwitz\n\n"
    "Troika Parser:\ngornekich\n\n"
    "TRT Parser:\nluu176, zinongli\n\n"
    "\e#v2.0 Fixes:\n\n"
    "Memory Safety:\nFatherDivine\n\n";

void metroflip_scene_credits_on_enter(void* context) {
    Metroflip* app = context;
    Widget* widget = app->widget;

    dolphin_deed(DolphinDeedNfcReadSuccess);
    widget_add_text_scroll_element(widget, 0, 0, 128, 64, credits_text);

    widget_add_button_element(
        widget, GuiButtonTypeRight, "Exit", metroflip_exit_widget_callback, app);

    view_dispatcher_switch_to_view(app->view_dispatcher, MetroflipViewWidget);
}

bool metroflip_scene_credits_on_event(void* context, SceneManagerEvent event) {
    Metroflip* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == GuiButtonTypeLeft) {
            consumed = scene_manager_previous_scene(app->scene_manager);
        }
    } else if(event.type == SceneManagerEventTypeBack) {
        scene_manager_search_and_switch_to_previous_scene(app->scene_manager, MetroflipSceneStart);
        consumed = true;
    }
    return consumed;
}

void metroflip_scene_credits_on_exit(void* context) {
    Metroflip* app = context;
    widget_reset(app->widget);
    UNUSED(context);
}
