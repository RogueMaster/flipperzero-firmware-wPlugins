#include "../value_block_editor_i.h"

void vbe_scene_leave_confirm_on_enter(void* context) {
    VbeApp* app = context;
    const uint8_t n = vbe_session_change_count(app->session);
    FuriString* text = furi_string_alloc_printf(
        "%d change%s not %s.\nLeave anyway?",
        n,
        n == 1 ? "" : "s",
        app->session->mode == VbeModeCard ? "written" : "saved");
    vbe_show_dialog(app, "Unsaved changes", furi_string_get_cstr(text), "Stay", NULL, "Leave");
    furi_string_free(text);
}

bool vbe_scene_leave_confirm_on_event(void* context, SceneManagerEvent event) {
    VbeApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == VbeCustomEventDialogLeft) {
            consumed = scene_manager_previous_scene(app->scene_manager);
        } else if(event.event == VbeCustomEventDialogRight) {
            vbe_session_revert_all(app->session);
            consumed = scene_manager_search_and_switch_to_previous_scene(
                app->scene_manager, VbeSceneMain);
        }
    }
    return consumed;
}

void vbe_scene_leave_confirm_on_exit(void* context) {
    VbeApp* app = context;
    dialog_ex_reset(app->dialog_ex);
}
