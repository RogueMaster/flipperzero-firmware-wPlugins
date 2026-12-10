#include "fliplock_enter_password_scene.h"

/**
 * @brief Handle the callback result and update scene state or emit a scene event.
 *
 * @param context Shared application or callback context used to access FlipLock state and services.
 * @return None.
 */
void fliplock_enter_password_result_callback(void* context) {
    App* app = context;

    if(!app->new_password_buffer ||
       strlen(app->new_password_buffer) == 0) {
        FURI_LOG_E(
            FLIPLOCK_ENTER_PASSWORD_FLAG,
            "Failed to populate new password buffer");
        return;
    }

    scene_manager_handle_custom_event(
        app->scene_manager, FlipLockEnterPasswordEventSubmitPassword);
}

/**
 * @brief Initialize and display this scene and its scene-specific UI state.
 *
 * @param context Shared application or callback context used to access FlipLock state and services.
 * @return None.
 */
void fliplock_enter_password_on_enter(void* context) {
    App* app = context;
    bool clear_text = false;

    if(!app->new_password_buffer) {
        app->new_password_buffer = malloc(FLIPLOCK_PASSWORD_MAX_SIZE);
        app->new_password_buffer[0] = '\0';
    }

    text_input_reset(app->text_input);
    text_input_set_header_text(app->text_input, "Enter Password");
    text_input_set_result_callback(
        app->text_input,
        fliplock_enter_password_result_callback,
        app,
        app->new_password_buffer,
        FLIPLOCK_PASSWORD_MAX_SIZE,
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
bool fliplock_enter_password_on_event(
    void* context,
    SceneManagerEvent event) {
    App* app = context;
    bool consumed = false;

    switch(event.type) {
    case SceneManagerEventTypeBack:
        if(app->new_password_buffer &&
           strlen(app->new_password_buffer) == 0) {
            free(app->new_password_buffer);
            app->new_password_buffer = NULL;
        }
        break;
    case SceneManagerEventTypeCustom:
        switch(event.event) {
        case FlipLockEnterPasswordEventSubmitPassword:
            if(app->in_edit_mode) {
                scene_manager_search_and_switch_to_previous_scene(
                    app->scene_manager, FlipLockScene_PasswordEdit);
                consumed = true;
            } else {
                scene_manager_search_and_switch_to_previous_scene(
                    app->scene_manager, FlipLockScene_PasswordEntry);
                consumed = true;
            }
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
void fliplock_enter_password_on_exit(void* context) {
    App* app = context;

    text_input_reset(app->text_input);
}
