#include "../paxton_app.h"

#include <paxton_scribe_icons.h>

void paxton_scene_saved_on_enter(void* context) {
    PaxtonApp* app = context;
    // Only a save makes it otherwise, and without it the list opens the folder above
    paxton_file_make_folder(app->storage);

    // Start where the last fob was, on a copy: app->path must stay when nothing is picked
    FuriString* path = furi_string_alloc_set(
        paxton_app_is_saved(app) ? furi_string_get_cstr(app->path) : PAXTON_FOLDER);

    DialogsFileBrowserOptions options;
    dialog_file_browser_set_basic_options(&options, PAXTON_EXTENSION, &I_fob_10px);
    options.base_path = PAXTON_FOLDER;

    if(dialog_file_browser_show(app->dialogs, path, path, &options) &&
       paxton_app_open(app, furi_string_get_cstr(path))) {
        scene_manager_next_scene(app->scene_manager, PaxtonSceneFob);
    } else {
        scene_manager_previous_scene(app->scene_manager);
    }
    furi_string_free(path);
}

bool paxton_scene_saved_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

void paxton_scene_saved_on_exit(void* context) {
    UNUSED(context);
}
