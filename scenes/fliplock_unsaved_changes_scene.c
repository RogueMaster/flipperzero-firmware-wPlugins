#include "fliplock_unsaved_changes_scene.h"

/**
 * @brief Handle the callback result and update scene state or emit a scene event.
 *
 * @param result User-selected dialog or GUI result.
 * @param context Shared application or callback context used to access FlipLock state and services.
 * @return None.
 */
void fliplock_unsaved_changes_result_callback(
    DialogExResult result,
    void* context) {
    App* app = context;

    switch(result) {
    case DialogExResultLeft:
        scene_manager_handle_custom_event(
            app->scene_manager,
            FlipLockUnsavedChangesSceneEventRemoveChanges);
        break;
    case DialogExResultRight:
        scene_manager_handle_custom_event(
            app->scene_manager, FlipLockUnsavedChangesSceneEventReturn);
        break;
    default:
        break;
    }
}

/**
 * @brief Initialize and display this scene and its scene-specific UI state.
 *
 * @param context Shared application or callback context used to access FlipLock state and services.
 * @return None.
 */
void fliplock_unsaved_changes_on_enter(void* context) {
    App* app = context;

    dialog_ex_reset(app->dialog);
    dialog_ex_set_header(
        app->dialog, "Unsaved Changes", 64U, 22U, AlignCenter, AlignCenter);
    dialog_ex_set_text(
        app->dialog,
        "Do you wish to discard them?",
        64U,
        35U,
        AlignCenter,
        AlignCenter);
    dialog_ex_set_left_button_text(app->dialog, "Discard");
    dialog_ex_set_right_button_text(app->dialog, "Return");
    dialog_ex_set_result_callback(
        app->dialog, fliplock_unsaved_changes_result_callback);
    dialog_ex_set_context(app->dialog, app);

    view_dispatcher_switch_to_view(
        app->view_dispatcher, FlipLockModules_Dialog);
}

/**
 * @brief Process a scene-manager event and report whether the event was consumed.
 *
 * @param context Shared application or callback context used to access FlipLock state and services.
 * @param event Scene or input event delivered for processing.
 * @return True when the operation succeeds or event is consumed; false otherwise.
 */
bool fliplock_unsaved_changes_on_event(
    void* context,
    SceneManagerEvent event) {
    App* app = context;
    bool consumed = false;

    switch(event.type) {
    case SceneManagerEventTypeCustom:
        switch(event.event) {
        case FlipLockUnsavedChangesSceneEventRemoveChanges:
            if(app->new_password_label_buffer) {
                free(app->new_password_label_buffer);
                app->new_password_label_buffer = NULL;
            }
            if(app->new_password_username_buffer) {
                free(app->new_password_username_buffer);
                app->new_password_username_buffer = NULL;
            }
            if(app->new_password_buffer) {
                free(app->new_password_buffer);
                app->new_password_buffer = NULL;
            }
            if(app->in_edit_mode) {
                if(app->old_password_label_buffer) {
                    free(app->old_password_label_buffer);
                    app->old_password_label_buffer = NULL;
                }
                if(app->old_password_username_buffer) {
                    free(app->old_password_username_buffer);
                    app->old_password_username_buffer = NULL;
                }
                if(app->old_password_buffer) {
                    free(app->old_password_buffer);
                    app->old_password_buffer = NULL;
                }
            }
            if(app->current_password_label) {
                free(app->current_password_label);
                app->current_password_label = NULL;
            }

            scene_manager_search_and_switch_to_previous_scene(
                app->scene_manager, FlipLockScene_PasswordBrowser);
            consumed = true;
            break;
        case FlipLockUnsavedChangesSceneEventReturn:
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
void fliplock_unsaved_changes_on_exit(void* context) {
    App* app = context;

    dialog_ex_reset(app->dialog);
}
