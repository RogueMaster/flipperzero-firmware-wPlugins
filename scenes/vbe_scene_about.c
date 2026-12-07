#include "../value_block_editor_i.h"

void vbe_scene_about_on_enter(void* context) {
    VbeApp* app = context;

    widget_add_text_scroll_element(
        app->widget,
        0,
        0,
        128,
        64,
        "\e#Value Block Editor\e#\n"
        "v" VBE_VERSION "\n"
        "by YaBa (Filipe Polido)\n"
        "github.com/yaba\n"
        "\n"
        "Edit value blocks and numeric fields of a MIFARE Classic 1K, on a card or in a dump.\n"
        "\n"
        "- Card: read, edit, write\n"
        "- Dump: saved as _vbe.nfc\n"
        "- Custom field layouts\n"
        "- Never writes trailers\n"
        "- Verifies every write");

    vbe_switch_view(app, VbeViewWidget);
}

bool vbe_scene_about_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

void vbe_scene_about_on_exit(void* context) {
    VbeApp* app = context;
    widget_reset(app->widget);
}
