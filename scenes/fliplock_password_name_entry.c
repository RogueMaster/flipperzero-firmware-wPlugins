#include "fliplock_password_name_entry.h"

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

void fliplock_password_name_entry_on_enter(void* context) {
    App* app = context;
    bool clear_text = true;
    app->new_password_label_buffer = malloc(FLIPLOCK_ENTRY_NAME_MAX_SIZE);
    app->new_password_label_buffer[0] = '\0';
    FURI_LOG_D(
        FLIPLOCK_PASSWORD_NAME_ENTRY_FLAG,
        "Length of password label buffer: %i",
        strlen(app->new_password_label_buffer));

    text_input_reset(app->text_input);
    text_input_set_header_text(app->text_input, "Enter Name for File");
    text_input_set_result_callback(
        app->text_input,
        fliplock_password_name_entry_result_callback,
        context,
        app->new_password_label_buffer,
        FLIPLOCK_ENTRY_NAME_MAX_SIZE,
        clear_text);

    view_dispatcher_switch_to_view(
        app->view_dispatcher, FlipLockModules_TextInputEditor);
}

bool fliplock_password_name_entry_on_event(
    void* context,
    SceneManagerEvent event) {
    App* app = context;
    bool consumed = false;

    switch(event.type) {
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

void fliplock_password_name_entry_on_exit(void* context) {
    App* app = context;
    FURI_LOG_D(
        FLIPLOCK_PASSWORD_NAME_ENTRY_FLAG,
        "Length of password label buffer on exit: %i",
        strlen(app->new_password_label_buffer));

    if(app->new_password_label_buffer &&
       strlen(app->new_password_label_buffer) == 0) {
        free(app->new_password_label_buffer);
        app->new_password_label_buffer = NULL;
        FURI_LOG_D(
            FLIPLOCK_PASSWORD_NAME_ENTRY_FLAG,
            "Freed password label buffer");
    }

    text_input_reset(app->text_input);
}
