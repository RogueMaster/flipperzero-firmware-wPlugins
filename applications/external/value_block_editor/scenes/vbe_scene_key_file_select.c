#include "../value_block_editor_i.h"

#include <toolbox/path.h>

// The file browser blocks, so it runs from on_enter and reports through custom events.

void vbe_scene_key_file_select_on_enter(void* context) {
    VbeApp* app = context;

    DialogsFileBrowserOptions options;
    dialog_file_browser_set_basic_options(&options, "*", &I_app_icon_10px);
    options.base_path = EXT_PATH("nfc");
    options.skip_assets = false; // the keys usually live in nfc/assets
    options.hide_dot_files = true;

    FuriString* start = furi_string_alloc_set(
        furi_string_empty(app->settings.key_file) ? EXT_PATH("nfc/assets") :
                                                    furi_string_get_cstr(app->settings.key_file));
    FuriString* chosen = furi_string_alloc();

    uint32_t event = VbeCustomEventKeyFileCancelled;
    if(dialog_file_browser_show(app->dialogs, chosen, start, &options)) {
        VbeKeyList list;
        const VbeKeysResult kr = vbe_keys_load(furi_string_get_cstr(chosen), &list);
        if(kr == VbeKeysOk) {
            // Kept for the next read, so the file is parsed only once.
            vbe_keys_free(&app->key_list);
            app->key_list = list;
            memset(&list, 0, sizeof(list));
            furi_string_set(app->settings.key_file, chosen);
            vbe_settings_save(app->storage, &app->settings);

            FuriString* name = furi_string_alloc();
            path_extract_filename(chosen, name, false);
            furi_string_printf(app->dialog_text, "Keys: %s", furi_string_get_cstr(name));
            furi_string_free(name);
            event = VbeCustomEventKeyFileChosen;
        } else {
            app->error_header = "Cannot use file";
            app->error_text = kr == VbeKeysTooBig ? "File too big." :
                                                    "No usable keys\nin this file.";
            app->error_back_to = VbeSceneReadMenu;
            event = VbeCustomEventKeyFileInvalid;
        }
        vbe_keys_free(&list);
    }

    furi_string_free(chosen);
    furi_string_free(start);
    view_dispatcher_send_custom_event(app->view_dispatcher, event);
}

bool vbe_scene_key_file_select_on_event(void* context, SceneManagerEvent event) {
    VbeApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        consumed = true;
        if(event.event == VbeCustomEventKeyFileChosen) {
            // Read menu shows the toast through a string that outlives this scene.
            snprintf(
                app->error_buf,
                sizeof(app->error_buf),
                "%s",
                furi_string_get_cstr(app->dialog_text));
            app->pending_toast = app->error_buf;
            scene_manager_previous_scene(app->scene_manager);
        } else if(event.event == VbeCustomEventKeyFileInvalid) {
            scene_manager_next_scene(app->scene_manager, VbeSceneError);
        } else if(event.event == VbeCustomEventKeyFileCancelled) {
            scene_manager_previous_scene(app->scene_manager);
        } else {
            consumed = false;
        }
    }
    return consumed;
}

void vbe_scene_key_file_select_on_exit(void* context) {
    UNUSED(context);
}
