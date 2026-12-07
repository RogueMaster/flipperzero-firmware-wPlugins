#include "../value_block_editor_i.h"

#include <toolbox/path.h>

static bool vbe_scene_save_as_do_save(VbeApp* app) {
    if(vbe_save_dump(app)) {
        scene_manager_next_scene(app->scene_manager, VbeSceneSaved);
    } else {
        scene_manager_next_scene(app->scene_manager, VbeSceneError);
    }
    return true;
}

void vbe_scene_save_as_on_enter(void* context) {
    VbeApp* app = context;

    FuriString* dir = furi_string_alloc();
    FuriString* name = furi_string_alloc();
    path_extract_dirname(furi_string_get_cstr(app->out_path), dir);
    path_extract_basename(furi_string_get_cstr(app->out_path), name);
    FuriString* text = furi_string_alloc_printf(
        "%s\nin %s", furi_string_get_cstr(name), furi_string_get_cstr(dir));
    vbe_show_dialog(app, "Save as", furi_string_get_cstr(text), "Back", NULL, "Save");
    furi_string_free(text);
    furi_string_free(name);
    furi_string_free(dir);
}

bool vbe_scene_save_as_on_event(void* context, SceneManagerEvent event) {
    VbeApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == VbeCustomEventDialogLeft) {
            consumed = scene_manager_previous_scene(app->scene_manager);
        } else if(event.event == VbeCustomEventDialogRight) {
            if(storage_file_exists(app->storage, furi_string_get_cstr(app->out_path))) {
                scene_manager_next_scene(app->scene_manager, VbeSceneExists);
                consumed = true;
            } else {
                consumed = vbe_scene_save_as_do_save(app);
            }
        }
    }
    return consumed;
}

void vbe_scene_save_as_on_exit(void* context) {
    VbeApp* app = context;
    dialog_ex_reset(app->dialog_ex);
}
