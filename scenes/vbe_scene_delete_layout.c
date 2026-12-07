#include "../value_block_editor_i.h"

#include <stdio.h>

void vbe_scene_delete_layout_on_enter(void* context) {
    VbeApp* app = context;
    char text[32];
    snprintf(text, sizeof(text), "Remove \"%s\"?", app->layouts[app->edit_layout].name);
    vbe_show_dialog(app, "Delete layout", text, "Keep", NULL, "Delete");
}

bool vbe_scene_delete_layout_on_event(void* context, SceneManagerEvent event) {
    VbeApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == VbeCustomEventDialogLeft) {
            consumed = scene_manager_previous_scene(app->scene_manager);
        } else if(event.event == VbeCustomEventDialogRight) {
            const int8_t i = app->edit_layout;
            for(uint8_t k = i; k + 1 < app->layout_count; k++) {
                app->layouts[k] = app->layouts[k + 1];
            }
            app->layout_count--;
            app->edit_layout = -1;
            // FieldSetup may be below this scene and must not end up on the next layout.
            if(app->setup_layout == i) {
                app->setup_layout = -1;
            } else if(app->setup_layout > i) {
                app->setup_layout--;
            }
            app->pending_toast = vbe_layouts_save(app->storage, app->layouts, app->layout_count) ?
                                     "Deleted" :
                                     "Removed here, not on SD";
            consumed = scene_manager_search_and_switch_to_previous_scene(
                app->scene_manager, app->name_from_setup ? VbeSceneAdvanced : VbeSceneField);
        }
    }
    return consumed;
}

void vbe_scene_delete_layout_on_exit(void* context) {
    VbeApp* app = context;
    dialog_ex_reset(app->dialog_ex);
}
