#include "../value_block_editor_i.h"

void vbe_scene_not_allowed_on_enter(void* context) {
    VbeApp* app = context;
    vbe_show_dialog(app, "Not allowed", app->blocked_text, NULL, "OK", NULL);
}

bool vbe_scene_not_allowed_on_event(void* context, SceneManagerEvent event) {
    VbeApp* app = context;
    bool consumed = false;
    if(event.type == SceneManagerEventTypeCustom && event.event == VbeCustomEventDialogCenter) {
        consumed = scene_manager_previous_scene(app->scene_manager);
    }
    return consumed;
}

void vbe_scene_not_allowed_on_exit(void* context) {
    VbeApp* app = context;
    dialog_ex_reset(app->dialog_ex);
}
