#include "fliplock_username_generation_result_scene.h"

/**
 * @brief Handle the callback result and update scene state or emit a scene event.
 *
 * @param result User-selected dialog or GUI result.
 * @param context Shared application or callback context used to access FlipLock state and services.
 * @return None.
 */
void fliplock_username_generation_result_input_callback(
    DialogExResult result,
    void* context) {
    App* app = context;

    switch(result) {
    case DialogExResultCenter:
        scene_manager_handle_custom_event(
            app->scene_manager,
            FlipLockUsernameGenerationResultEventContinue);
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
void fliplock_username_generation_result_on_enter(void* context) {
    App* app = context;

    dialog_ex_reset(app->dialog);
    dialog_ex_set_header(
        app->dialog, "Username", 64U, 22U, AlignCenter, AlignCenter);
    dialog_ex_set_text(
        app->dialog,
        app->new_password_username_buffer,
        64U,
        32U,
        AlignCenter,
        AlignCenter);
    dialog_ex_set_center_button_text(app->dialog, "Continue");
    dialog_ex_set_result_callback(
        app->dialog, fliplock_username_generation_result_input_callback);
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
bool fliplock_username_generation_result_on_event(
    void* context,
    SceneManagerEvent event) {
    App* app = context;
    bool consumed = false;

    switch(event.type) {
    case SceneManagerEventTypeBack:
        if(app->in_edit_mode) {
            scene_manager_search_and_switch_to_previous_scene(
                app->scene_manager, FlipLockScene_PasswordEdit);
        } else {
            scene_manager_search_and_switch_to_previous_scene(
                app->scene_manager, FlipLockScene_PasswordEntry);
        }
        consumed = true;
        break;
    case SceneManagerEventTypeCustom:
        switch(event.event) {
        case FlipLockUsernameGenerationResultEventContinue:
            if(app->in_edit_mode) {
                scene_manager_search_and_switch_to_previous_scene(
                    app->scene_manager, FlipLockScene_PasswordEdit);
            } else {
                scene_manager_search_and_switch_to_previous_scene(
                    app->scene_manager, FlipLockScene_PasswordEntry);
            }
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
void fliplock_username_generation_result_on_exit(void* context) {
    App* app = context;

    dialog_ex_reset(app->dialog);
}
