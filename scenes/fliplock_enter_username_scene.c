#include "fliplock_enter_username_scene.h"

void fliplock_enter_username_callback(void* context) {
    App* app = context;
    furi_assert(app->current_display_path != NULL);

    if(!app->new_password_username_buffer ||
       strlen(app->new_password_username_buffer) == 0) {
        FURI_LOG_E(
            FLIPLOCK_ENTER_USERNAME_FLAG,
            "Failed to populate new username buffer");

        return;
    }

    scene_manager_handle_custom_event(
        app->scene_manager, FlipLockEnterUsernameEventSubmitName);
}

void fliplock_enter_username_on_enter(void* context) {
    App* app = context;

    if(!app->new_password_username_buffer) {
        app->new_password_username_buffer =
            malloc(FLIPLOCK_USERNAME_MAX_SIZE);
        app->new_password_username_buffer[0] = '\0';
    }

    bool clear_text = false;

    text_input_reset(app->text_input);
    text_input_set_header_text(app->text_input, "Enter Username");
    text_input_set_result_callback(
        app->text_input,
        fliplock_enter_username_callback,
        app,
        app->new_password_username_buffer,
        FLIPLOCK_USERNAME_MAX_SIZE,
        clear_text);

    view_dispatcher_switch_to_view(
        app->view_dispatcher, FlipLockModules_TextInputEditor);
}

bool fliplock_enter_username_on_event(
    void* context,
    SceneManagerEvent event) {
    App* app = context;
    bool consumed = false;

    switch(event.type) {
    case SceneManagerEventTypeBack:
        if(app->new_password_username_buffer &&
           strlen(app->new_password_username_buffer) == 0) {
            free(app->new_password_username_buffer);
            app->new_password_username_buffer = NULL;
        }
        break;
    case SceneManagerEventTypeCustom:
        switch(event.event) {
        case FlipLockEnterUsernameEventSubmitName:
            if(app->in_edit_mode) {
                scene_manager_search_and_switch_to_previous_scene(
                    app->scene_manager, FlipLockScene_PasswordEdit);
                consumed = true;
                break;
            } else {
                scene_manager_search_and_switch_to_previous_scene(
                    app->scene_manager, FlipLockScene_PasswordEntry);
                consumed = true;
                break;
            }
        }
        break;
    default:
        break;
    }

    return consumed;
}

void fliplock_enter_username_on_exit(void* context) {
    App* app = context;

    text_input_reset(app->text_input);
}
