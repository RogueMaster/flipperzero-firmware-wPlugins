#include "../paxton_app.h"

void paxton_scene_about_on_enter(void* context) {
    PaxtonApp* app = context;

    widget_add_text_scroll_element(
        app->widget,
        0,
        0,
        128,
        64,
        "\e#Paxton Scribe " FAP_VERSION "\n"
        "Reads Paxton Net2 and\n"
        "Switch2 fobs and cards.\n"
        "Not made or approved by\n"
        "Paxton. Use it only with fobs\n"
        "you own or may test.\n"
        "\e#Export as EM4100\n"
        "Makes a key for the 125 kHz\n"
        "RFID app, with the number a\n"
        "reader knows the fob by. It\n"
        "works only on a reader that\n"
        "accepts EM4100.\n"
        "\e#Saved fobs\n"
        "On the SD card, in the folder\n"
        "apps_data/paxton_scribe.\n"
        "\e#Thanks\n"
        "flipper-hitag2 by ilionel,\n"
        "Proxmark3\n");
    view_dispatcher_switch_to_view(app->view_dispatcher, PaxtonAppViewWidget);
}

bool paxton_scene_about_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

void paxton_scene_about_on_exit(void* context) {
    PaxtonApp* app = context;
    widget_reset(app->widget);
}
