#include "../value_block_editor_i.h"

void vbe_scene_discard_confirm_on_enter(void* context) {
    VbeApp* app = context;
    const uint8_t n = vbe_session_change_count(app->session);
    FuriString* text =
        furi_string_alloc_printf("Drop %d queued\nchange%s?", n, n == 1 ? "" : "s");
    vbe_show_dialog(app, "Discard changes", furi_string_get_cstr(text), "Keep", NULL, "Drop");
    furi_string_free(text);
}

bool vbe_scene_discard_confirm_on_event(void* context, SceneManagerEvent event) {
    VbeApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == VbeCustomEventDialogLeft) {
            consumed = scene_manager_previous_scene(app->scene_manager);
        } else if(event.event == VbeCustomEventDialogRight) {
            vbe_session_revert_all(app->session);
            app->pending_toast = "Discarded";
            consumed = scene_manager_previous_scene(app->scene_manager);
        }
    }
    return consumed;
}

void vbe_scene_discard_confirm_on_exit(void* context) {
    VbeApp* app = context;
    dialog_ex_reset(app->dialog_ex);
}
