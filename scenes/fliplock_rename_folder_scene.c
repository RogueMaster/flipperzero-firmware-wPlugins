#include "fliplock_rename_folder_scene.h"

/**
 * @brief Handle the callback result and update scene state or emit a scene event.
 *
 * @param context Shared application or callback context used to access FlipLock state and services.
 * @return None.
 */
void fliplock_rename_folder_scene_result_callback(void* context) {
    App* app = context;
    furi_assert(app->current_display_path != NULL);
    furi_assert(app->new_folder_label_buffer != NULL);
    furi_assert(app->old_folder_label_buffer != NULL);

    FuriString* old_folder_path =
        furi_string_alloc_set(app->current_display_path);
    FuriString* dir_new_path =
        furi_string_alloc_set(app->current_display_path);
    path_append(old_folder_path, app->old_folder_label_buffer);
    path_append(dir_new_path, app->new_folder_label_buffer);

    if(furi_string_equal(old_folder_path, dir_new_path)) {
        furi_string_free(old_folder_path);
        furi_string_free(dir_new_path);

        return;
    }

    FS_Error dir_rename_error = storage_common_rename(
        app->storage,
        furi_string_get_cstr(old_folder_path),
        furi_string_get_cstr(dir_new_path));

    if(dir_rename_error != FSE_OK) {
        FURI_LOG_E(
            FLIPLOCK_RENAME_FOLDER_FLAG, "Failed to rename directory");
        if(dir_new_path) {
            furi_string_free(dir_new_path);
        }
        if(old_folder_path) {
            furi_string_free(old_folder_path);
        }

        return;
    }

    FURI_LOG_I(
        FLIPLOCK_RENAME_FOLDER_FLAG,
        "Successfully created folder %s",
        furi_string_get_cstr(dir_new_path));

    furi_string_free(old_folder_path);
    furi_string_free(dir_new_path);

    scene_manager_handle_custom_event(
        app->scene_manager, FlipLockRenameFolderSceneEventSubmitNewName);
}

/**
 * @brief Initialize and display this scene and its scene-specific UI state.
 *
 * @param context Shared application or callback context used to access FlipLock state and services.
 * @return None.
 */
void fliplock_rename_folder_scene_on_enter(void* context) {
    App* app = context;
    bool clear_text = false;

    text_input_reset(app->text_input);
    text_input_set_header_text(app->text_input, "Enter New Name");
    text_input_set_result_callback(
        app->text_input,
        fliplock_rename_folder_scene_result_callback,
        app,
        app->new_folder_label_buffer,
        FLIPLOCK_FOLDER_NAME_MAX_SIZE,
        clear_text);

    view_dispatcher_switch_to_view(
        app->view_dispatcher, FlipLockModules_TextInputEditor);
}
/**
 * @brief Process a scene-manager event and report whether the event was consumed.
 *
 * @param context Shared application or callback context used to access FlipLock state and services.
 * @param event Scene or input event delivered for processing.
 * @return True when the operation succeeds or event is consumed; false otherwise.
 */
bool fliplock_rename_folder_scene_on_event(
    void* context,
    SceneManagerEvent event) {
    App* app = context;
    bool consumed = false;

    switch(event.type) {
    case SceneManagerEventTypeCustom:
        switch(event.event) {
        case FlipLockRenameFolderSceneEventSubmitNewName:
            scene_manager_previous_scene(app->scene_manager);
            consumed = true;
            break;
        default:
            break;
        }
        break;
    default:
        break;
    }

    return consumed;
}
/**
 * @brief Clean up and reset resources owned by this scene.
 *
 * @param context Shared application or callback context used to access FlipLock state and services.
 * @return None.
 */
void fliplock_rename_folder_scene_on_exit(void* context) {
    App* app = context;

    if(app->new_folder_label_buffer) {
        free(app->new_folder_label_buffer);
        app->new_folder_label_buffer = NULL;
    }
    if(app->old_folder_label_buffer) {
        free(app->old_folder_label_buffer);
        app->old_folder_label_buffer = NULL;
    }

    text_input_reset(app->text_input);
}
