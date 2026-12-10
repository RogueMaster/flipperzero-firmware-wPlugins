#include "fliplock_password_name_entry.h"

/**
 * @brief Handle the callback result and update scene state or emit a scene event.
 *
 * @param context Shared application or callback context used to access FlipLock state and services.
 * @return None.
 */
void fliplock_password_name_entry_result_callback(void* context) {
    App* app = context;
    furi_assert(app->current_display_path != NULL);

    if(!app->new_password_label_buffer) {
        FURI_LOG_E(
            FLIPLOCK_PASSWORD_NAME_ENTRY_FLAG,
            "Failed to populate password label buffer");

        return;
    }

    scene_manager_handle_custom_event(
        app->scene_manager, FlipLockPasswordNameEntryEventSubmitName);
}

/**
 * @brief Initialize and display this scene and its scene-specific UI state.
 *
 * @param context Shared application or callback context used to access FlipLock state and services.
 * @return None.
 */
void fliplock_password_name_entry_on_enter(void* context) {
    App* app = context;
    bool clear_text = false;

    if(!app->new_password_label_buffer) {
        app->new_password_label_buffer =
            malloc(FLIPLOCK_ENTRY_NAME_MAX_SIZE);
        app->new_password_label_buffer[0] = '\0';
    }

    FURI_LOG_D(
        FLIPLOCK_PASSWORD_NAME_ENTRY_FLAG,
        "Length of password label buffer: %i",
        strlen(app->new_password_label_buffer));

    text_input_reset(app->text_input);
    text_input_set_header_text(app->text_input, "Enter Name for File");
    text_input_set_result_callback(
        app->text_input,
        fliplock_password_name_entry_result_callback,
        app,
        app->new_password_label_buffer,
        FLIPLOCK_ENTRY_NAME_MAX_SIZE,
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
bool fliplock_password_name_entry_on_event(
    void* context,
    SceneManagerEvent event) {
    App* app = context;
    bool consumed = false;

    switch(event.type) {
    case SceneManagerEventTypeBack:
        if(app->new_password_label_buffer &&
           strlen(app->new_password_label_buffer) == 0) {
            free(app->new_password_label_buffer);
            app->new_password_label_buffer = NULL;
            FURI_LOG_D(
                FLIPLOCK_PASSWORD_NAME_ENTRY_FLAG,
                "Freed password label buffer");
        }
        break;
    case SceneManagerEventTypeCustom:
        switch(event.event) {
        case FlipLockPasswordNameEntryEventSubmitName:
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
void fliplock_password_name_entry_on_exit(void* context) {
    App* app = context;

    text_input_reset(app->text_input);
}
