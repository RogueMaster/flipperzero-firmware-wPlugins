#include "fliplock_delete_password_confirmation_scene.h"

void fliplock_delete_password_confirmation_dialog_callback(
    DialogExResult result,
    void* context) {
    App* app = context;

    switch(result) {
    case DialogExResultLeft:
        scene_manager_handle_custom_event(
            app->scene_manager,
            FlipLockDeletePasswordConfirmationEventCancelRequest);
        break;
    case DialogExResultRight:
        scene_manager_handle_custom_event(
            app->scene_manager,
            FlipLockDeletePasswordConfirmationEventDeleteRequest);
        break;
    default:
        break;
    }
}

void fliplock_delete_password_confirmation_on_enter(void* context) {
    App* app = context;

    dialog_ex_reset(app->dialog);
    dialog_ex_set_header(
        app->dialog,
        "Do You Want To Delete",
        64U,
        22U,
        AlignCenter,
        AlignCenter);
    dialog_ex_set_text(
        app->dialog,
        app->current_password_label,
        64U,
        34,
        AlignCenter,
        AlignCenter);
    dialog_ex_set_left_button_text(app->dialog, "Cancel");
    dialog_ex_set_right_button_text(app->dialog, "Delete");
    dialog_ex_set_result_callback(
        app->dialog,
        fliplock_delete_password_confirmation_dialog_callback);
    dialog_ex_set_context(app->dialog, app);

    view_dispatcher_switch_to_view(
        app->view_dispatcher, FlipLockModules_Dialog);
}

bool fliplock_delete_password_confirmation_on_event(
    void* context,
    SceneManagerEvent event) {
    App* app = context;
    bool consumed = false;
    FuriString* file_path =
        furi_string_alloc_set(app->current_display_path);
    FS_Error delete_status = 0;

    switch(event.type) {
    case SceneManagerEventTypeCustom:
        switch(event.event) {
        case FlipLockDeletePasswordConfirmationEventCancelRequest:
            scene_manager_previous_scene(app->scene_manager);
            consumed = true;
            break;
        case FlipLockDeletePasswordConfirmationEventDeleteRequest:
            // Delete the selected file beneath the current folder, not a similarly named entry elsewhere.
            path_append(file_path, app->current_password_label);
            FURI_LOG_D(
                FLIPLOCK_DELETE_PASSWORD_CONFIRMATION_FLAG,
                "Path to delete: %s",
                furi_string_get_cstr(file_path));
            delete_status = storage_common_remove(
                app->storage, furi_string_get_cstr(file_path));
            if(!(delete_status == FSE_OK)) {
                FURI_LOG_E(
                    FLIPLOCK_DELETE_PASSWORD_CONFIRMATION_FLAG,
                    "Failed to delete: %s, %i",
                    furi_string_get_cstr(file_path),
                    delete_status);
            }
            scene_manager_previous_scene(app->scene_manager);
            consumed = true;
            break;
        }
        break;
    default:
        break;
    }

    if(file_path) {
        furi_string_free(file_path);
    }

    return consumed;
}

void fliplock_delete_password_confirmation_on_exit(void* context) {
    App* app = context;

    if(app->current_password_label) {
        free(app->current_password_label);
        app->current_password_label = NULL;
    }

    dialog_ex_reset(app->dialog);
}
