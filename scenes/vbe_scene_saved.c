#include "../value_block_editor_i.h"

void vbe_scene_saved_on_enter(void* context) {
    VbeApp* app = context;

    FuriString* text = furi_string_alloc_printf(
        "%s\nWrite it with the NFC app.", furi_string_get_cstr(app->out_path));
    vbe_show_dialog(app, "Saved", furi_string_get_cstr(text), NULL, "OK", NULL);
    furi_string_free(text);
}

bool vbe_scene_saved_on_event(void* context, SceneManagerEvent event) {
    VbeApp* app = context;
    bool consumed = false;

    if((event.type == SceneManagerEventTypeCustom && event.event == VbeCustomEventDialogCenter) ||
       event.type == SceneManagerEventTypeBack) {
        consumed = scene_manager_search_and_switch_to_previous_scene(
            app->scene_manager, VbeSceneCard);
    }
    return consumed;
}

void vbe_scene_saved_on_exit(void* context) {
    VbeApp* app = context;
    dialog_ex_reset(app->dialog_ex);
}
