#include "fliplock_password_info_scene.h"

/**
 * @brief Handle the callback result and update scene state or emit a scene event.
 *
 * @param result User-selected dialog or GUI result.
 * @param context Shared application or callback context used to access FlipLock state and services.
 * @return None.
 */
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

/**
 * @brief Initialize and display this scene and its scene-specific UI state.
 *
 * @param context Shared application or callback context used to access FlipLock state and services.
 * @return None.
 */
void fliplock_password_info_on_enter(void* context) {
    App* app = context;
    FuriString* file_path =
        furi_string_alloc_set(app->current_display_path);
    FuriString* contents = furi_string_alloc_set("Username: ");
    FuriString* username = furi_string_alloc();
    FuriString* password = furi_string_alloc();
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

    FuriString* credentialsFS = furi_string_alloc_set(credentials_buff);
    size_t newline = furi_string_search_char(credentialsFS, '\n', 0);

    if(newline != FURI_STRING_FAILURE) {
        furi_string_set_n(username, credentialsFS, 0, newline);
        furi_string_set_n(
            password,
            credentialsFS,
            newline + 1,
            furi_string_size(credentialsFS) - newline - 1);
    }

    furi_string_cat(contents, username);
    furi_string_cat(contents, "\nPassword: ");
    furi_string_cat(contents, password);

    dialog_ex_reset(app->dialog);
    dialog_ex_set_text(
        app->dialog,
        furi_string_get_cstr(contents),
        64U,
        30U,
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
    furi_string_free(contents);
    furi_string_free(username);
    furi_string_free(password);
    furi_string_free(credentialsFS);
    free(credentials_buff);
}

/**
 * @brief Process a scene-manager event and report whether the event was consumed.
 *
 * @param context Shared application or callback context used to access FlipLock state and services.
 * @param event Scene or input event delivered for processing.
 * @return True when the operation succeeds or event is consumed; false otherwise.
 */
bool fliplock_password_info_on_event(
    void* context,
    SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false; // event not handled
}

/**
 * @brief Clean up and reset resources owned by this scene.
 *
 * @param context Shared application or callback context used to access FlipLock state and services.
 * @return None.
 */
void fliplock_password_info_on_exit(void* context) {
    App* app = context;

    dialog_ex_reset(app->dialog);

    if(app->current_password_label) {
        free(app->current_password_label);
        app->current_password_label = NULL;
    }
}
