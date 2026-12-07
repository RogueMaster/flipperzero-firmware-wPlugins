#include "../value_block_editor_i.h"

#include <toolbox/path.h>

void vbe_scene_exists_on_enter(void* context) {
    VbeApp* app = context;

    FuriString* name = furi_string_alloc();
    path_extract_basename(furi_string_get_cstr(app->out_path), name);
    FuriString* text = furi_string_alloc_printf("Overwrite\n%s?", furi_string_get_cstr(name));
    vbe_show_dialog(app, "File exists", furi_string_get_cstr(text), "No", NULL, "Yes");
    furi_string_free(text);
    furi_string_free(name);
}

bool vbe_scene_exists_on_event(void* context, SceneManagerEvent event) {
    VbeApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == VbeCustomEventDialogLeft) {
            consumed = scene_manager_previous_scene(app->scene_manager);
        } else if(event.event == VbeCustomEventDialogRight) {
            consumed = true;
            if(vbe_save_dump(app)) {
                scene_manager_next_scene(app->scene_manager, VbeSceneSaved);
            } else {
                scene_manager_next_scene(app->scene_manager, VbeSceneError);
            }
        }
    }
    return consumed;
}

void vbe_scene_exists_on_exit(void* context) {
    VbeApp* app = context;
    dialog_ex_reset(app->dialog_ex);
}
