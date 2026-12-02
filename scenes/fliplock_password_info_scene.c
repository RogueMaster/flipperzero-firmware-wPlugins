#include "fliplock_password_info_scene.h"

void fliplock_password_info_result_callback(
    DialogExResult result,
    void* context) {
    App* app = context;

    switch(result) {
    case DialogExResultLeft:
        scene_manager_handle_back_event(app->scene_manager);
        break;
    default:
        break;
    }
}

void fliplock_password_info_on_enter(void* context) {
    App* app = context;
    FuriString* file_path =
        furi_string_alloc_set(app->current_display_path);
    FuriString* username_line = furi_string_alloc_set("Username: ");
    FuriString* password_line = furi_string_alloc_set("Password: ");
    char* credentials_buff = malloc(
        FLIPLOCK_USERNAME_MAX_SIZE + FLIPLOCK_PASSWORD_MAX_SIZE + 2);

    path_append(file_path, app->current_password_label);

    if(!storage_file_open(
           app->storage_file,
           furi_string_get_cstr(file_path),
           FSAM_READ,
           FSOM_OPEN_EXISTING)) {
        FURI_LOG_E(
            FLIPLOCK_PASSWORD_INFO_FLAG,
            "Failed to open %s",
            furi_string_get_cstr(file_path));
    }

    storage_file_read(
        app->storage_file,
        credentials_buff,
        FLIPLOCK_USERNAME_MAX_SIZE + FLIPLOCK_PASSWORD_MAX_SIZE);

    FURI_LOG_D(
        FLIPLOCK_PASSWORD_INFO_FLAG,
        "File contents: %s",
        credentials_buff);

    char* username = strtok(credentials_buff, "\n");
    FURI_LOG_D(
        FLIPLOCK_PASSWORD_INFO_FLAG,
        "After first token: %s",
        credentials_buff);
    char* password = strtok(NULL, "\n");
    FURI_LOG_D(
        FLIPLOCK_PASSWORD_INFO_FLAG,
        "After second token: %s",
        credentials_buff);

    furi_string_cat(username_line, username);
    furi_string_cat(password_line, password);

    dialog_ex_reset(app->dialog);
    dialog_ex_set_header(
        app->dialog,
        furi_string_get_cstr(username_line),
        64U,
        22U,
        AlignCenter,
        AlignCenter);
    dialog_ex_set_text(
        app->dialog,
        furi_string_get_cstr(password_line),
        64U,
        35,
        AlignCenter,
        AlignCenter);
    dialog_ex_set_left_button_text(app->dialog, "Back");
    dialog_ex_set_result_callback(
        app->dialog, fliplock_password_info_result_callback);
    dialog_ex_set_context(app->dialog, app);

    view_dispatcher_switch_to_view(
        app->view_dispatcher, FlipLockModules_Dialog);

    storage_file_close(app->storage_file);

    furi_string_free(file_path);
    furi_string_free(username_line);
    furi_string_free(password_line);
    free(credentials_buff);
}

bool fliplock_password_info_on_event(
    void* context,
    SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false; // event not handled
}

void fliplock_password_info_on_exit(void* context) {
    App* app = context;

    dialog_ex_reset(app->dialog);

    if(app->current_password_label) {
        free(app->current_password_label);
        app->current_password_label = NULL;
    }
}
