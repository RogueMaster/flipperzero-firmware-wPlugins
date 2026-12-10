#include "fliplock_username_generation_confirmation_scene.h"
#include "fliplock_lib/fliplock_password_generator.h"

/**
 * @brief Handle the callback result and update scene state or emit a scene event.
 *
 * @param result User-selected dialog or GUI result.
 * @param context Shared application or callback context used to access FlipLock state and services.
 * @return None.
 */
void fliplock_username_generation_confirmation_result_callback(
    DialogExResult result,
    void* context) {
    App* app = context;

    switch(result) {
    case DialogExResultRight:
        scene_manager_handle_custom_event(
            app->scene_manager,
            FlipLockUsernameGenerationConfirmationEventConfirm);
        break;
    case DialogExResultLeft:
        scene_manager_handle_custom_event(
            app->scene_manager,
            FlipLockUsernameGenerationConfirmationEventCancel);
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
void fliplock_username_generation_confirmation_on_enter(void* context) {
    App* app = context;

    dialog_ex_reset(app->dialog);
    dialog_ex_set_header(
        app->dialog,
        "Generate Username?",
        64U,
        12U,
        AlignCenter,
        AlignCenter);
    dialog_ex_set_text(
        app->dialog,
        "Doing so will overwrite\n previous username",
        64U,
        32U,
        AlignCenter,
        AlignCenter);
    dialog_ex_set_left_button_text(app->dialog, "Cancel");
    dialog_ex_set_right_button_text(app->dialog, "Yes");
    dialog_ex_set_result_callback(
        app->dialog,
        fliplock_username_generation_confirmation_result_callback);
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
bool fliplock_username_generation_confirmation_on_event(
    void* context,
    SceneManagerEvent event) {
    App* app = context;
    bool consumed = false;
    uint32_t username_length =
        (FLIPLOCK_USERNAME_MAX_SIZE / sizeof(char)) - 50;

    FURI_LOG_D(
        FLIPLOCK_USERNAME_GENERATION_CONFIRMATION_FLAG,
        "Username length: %li",
        username_length);

    switch(event.type) {
    case SceneManagerEventTypeCustom:
        switch(event.event) {
        case FlipLockUsernameGenerationConfirmationEventConfirm:
            if(app->new_password_username_buffer) {
                free(app->new_password_username_buffer);
                app->new_password_username_buffer = NULL;
            }
            app->new_password_username_buffer =
                malloc(FLIPLOCK_USERNAME_MAX_SIZE);

            generate_password(
                app->new_password_username_buffer, username_length);
            scene_manager_next_scene(
                app->scene_manager,
                FlipLockScene_UsernameGenerationResult);
            consumed = true;
            break;
        case FlipLockUsernameGenerationConfirmationEventCancel:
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
void fliplock_username_generation_confirmation_on_exit(void* context) {
    App* app = context;

    dialog_ex_reset(app->dialog);
}
