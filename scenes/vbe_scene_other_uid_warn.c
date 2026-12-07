#include "../value_block_editor_i.h"

void vbe_scene_other_uid_warn_on_enter(void* context) {
    VbeApp* app = context;

    char card[21];
    vbe_uid_to_str(app->session->orig, card, sizeof(card));
    FuriString* text = furi_string_alloc_printf(
        "Dump %s,\ncard %s.\nKeys used anyway.", app->dump_uid_str, card);
    vbe_show_dialog(app, "Keys from other card", furi_string_get_cstr(text), NULL, "OK", NULL);
    furi_string_free(text);
}

bool vbe_scene_other_uid_warn_on_event(void* context, SceneManagerEvent event) {
    VbeApp* app = context;
    bool consumed = false;

    if((event.type == SceneManagerEventTypeCustom && event.event == VbeCustomEventDialogCenter) ||
       event.type == SceneManagerEventTypeBack) {
        scene_manager_next_scene(app->scene_manager, VbeSceneReadDone);
        consumed = true;
    }
    return consumed;
}

void vbe_scene_other_uid_warn_on_exit(void* context) {
    VbeApp* app = context;
    dialog_ex_reset(app->dialog_ex);
}
