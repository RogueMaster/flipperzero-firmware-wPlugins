#include "fliplock_password_edit_scene.h"

/**
 * @brief Release all credential label, username, and password draft buffers.
 *
 * @param context Shared application or callback context used to access FlipLock state and services.
 * @return None.
 */
void fliplock_edit_reset_all_buffers(void* context) {
    App* app = context;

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
    if(app->current_password_label) {
        free(app->current_password_label);
        app->current_password_label = NULL;
    }
}

/**
 * @brief Load a credential file and populate the edit draft buffers.
 *
 * @param context Shared application or callback context used to access FlipLock state and services.
 * @return None.
 */
void set_current_credential_buffers(void* context) {
    App* app = context;
    char* credentials_buff = malloc(
        FLIPLOCK_USERNAME_MAX_SIZE + FLIPLOCK_PASSWORD_MAX_SIZE + 2);
    FuriString* file_path =
        furi_string_alloc_set(app->current_display_path);
    FuriString* file_name =
        furi_string_alloc_set(app->current_password_label);
    FuriString* username = furi_string_alloc();
    FuriString* password = furi_string_alloc();
    path_append(file_path, app->current_password_label);
    path_extract_filename_no_ext(
        furi_string_get_cstr(file_path), file_name);
    app->old_password_label_buffer =
        strdup(furi_string_get_cstr(file_name));

    if(!storage_file_open(
           app->storage_file,
           furi_string_get_cstr(file_path),
           FSAM_READ,
           FSOM_OPEN_EXISTING)) {
        FURI_LOG_E(
            FLIPLOCK_PASSWORD_EDIT_SCENE_FLAG,
            "Failed to open %s",
            furi_string_get_cstr(file_path));
        free(credentials_buff);
        furi_string_free(file_path);
        furi_string_free(file_name);
        furi_string_free(username);
        furi_string_free(password);
        return;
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

    app->old_password_username_buffer =
        strdup(furi_string_get_cstr(username));
    app->old_password_buffer = strdup(furi_string_get_cstr(password));
    app->new_password_label_buffer =
        strdup(app->old_password_label_buffer);
    app->new_password_username_buffer =
        strdup(app->old_password_username_buffer);
    app->new_password_buffer = strdup(app->old_password_buffer);
    free(credentials_buff);
    furi_string_free(file_path);
    furi_string_free(file_name);
    furi_string_free(username);
    furi_string_free(password);
    furi_string_free(credentialsFS);
    storage_file_close(app->storage_file);
}

/**
 * @brief Compare edit draft buffers with the originally loaded credential values.
 *
 * @param context Shared application or callback context used to access FlipLock state and services.
 * @return True when the operation succeeds or event is consumed; false otherwise.
 */
bool credentials_have_been_changed(void* context) {
    App* app = context;
    bool changed = false;

    if(app->old_password_label_buffer &&
       strncmp(
           app->old_password_label_buffer,
           app->new_password_label_buffer,
           FLIPLOCK_ENTRY_NAME_MAX_SIZE) != 0) {
        changed = true;
    }
    if(app->old_password_username_buffer &&
       strncmp(
           app->old_password_username_buffer,
           app->new_password_username_buffer,
           FLIPLOCK_USERNAME_MAX_SIZE) != 0) {
        changed = true;
    }
    if(app->old_password_buffer && strncmp(
                                       app->old_password_buffer,
                                       app->new_password_buffer,
                                       FLIPLOCK_PASSWORD_MAX_SIZE) != 0) {
        changed = true;
    }

    return changed;
}

/**
 * @brief Rename and rewrite a credential entry from its edit draft buffers.
 *
 * @param context Shared application or callback context used to access FlipLock state and services.
 * @return True when the operation succeeds or event is consumed; false otherwise.
 */
bool change_password_entry_data(void* context) {
    App* app = context;
    bool success = false;
    FuriString* oldFilePath =
        furi_string_alloc_set(app->current_display_path);
    FuriString* newFilePath =
        furi_string_alloc_set(app->current_display_path);
    FuriString* passwordCredentials =
        furi_string_alloc_set(app->new_password_username_buffer);
    path_append(oldFilePath, app->old_password_label_buffer);
    path_append(newFilePath, app->new_password_label_buffer);
    furi_string_cat(oldFilePath, ".txt");
    furi_string_cat(newFilePath, ".txt");
    furi_string_cat(passwordCredentials, "\n");
    furi_string_cat(passwordCredentials, app->new_password_buffer);
    furi_string_cat(passwordCredentials, "\n");

    FS_Error rename_result = storage_common_rename(
        app->storage,
        furi_string_get_cstr(oldFilePath),
        furi_string_get_cstr(newFilePath));

    if(rename_result != FSE_OK) {
        FURI_LOG_E(
            FLIPLOCK_PASSWORD_EDIT_SCENE_FLAG,
            "Failed to rename %s to %s for reason %d",
            furi_string_get_cstr(oldFilePath),
            furi_string_get_cstr(newFilePath),
            rename_result);
        furi_string_free(oldFilePath);
        furi_string_free(newFilePath);
        furi_string_free(passwordCredentials);
        return false;
    }

    if(storage_file_open(
           app->storage_file,
           furi_string_get_cstr(newFilePath),
           FSAM_WRITE,
           FSOM_CREATE_ALWAYS)) {
        size_t written = storage_file_write(
            app->storage_file,
            furi_string_get_cstr(passwordCredentials),
            strlen(furi_string_get_cstr(passwordCredentials)));

        if(written != strlen(furi_string_get_cstr(passwordCredentials))) {
            FURI_LOG_E(
                FLIPLOCK_PASSWORD_EDIT_SCENE_FLAG,
                "Failed to write new credentials to %s",
                furi_string_get_cstr(newFilePath));
            success = false;
        } else {
            success = true;
        }
    }

    storage_file_close(app->storage_file);

    furi_string_free(oldFilePath);
    furi_string_free(newFilePath);
    furi_string_free(passwordCredentials);

    return success;
}

/**
 * @brief Handle the callback result and update scene state or emit a scene event.
 *
 * @param context Shared application or callback context used to access FlipLock state and services.
 * @param index Selected item or callback action index.
 * @return None.
 */
void fliplock_password_edit_item_callback(void* context, uint32_t index) {
    App* app = context;

    switch(index) {
    case FlipLockPasswordEditItemLabel:
        scene_manager_handle_custom_event(
            app->scene_manager,
            FlipLockPasswordEditEventGoToFileNameEntry);
        break;
    case FlipLockPasswordEditItemUsername:
        scene_manager_handle_custom_event(
            app->scene_manager,
            FlipLockPasswordEditEventGoToUsernameEntry);
        break;
    case FlipLockPasswordEditItemPassword:
        scene_manager_handle_custom_event(
            app->scene_manager,
            FlipLockPasswordEditEventGoToPasswordEntry);
        break;
    case FlipLockPasswordEditItemSave:
        scene_manager_handle_custom_event(
            app->scene_manager, FlipLockPasswordEditEventSaveChanges);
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
void fliplock_password_edit_on_enter(void* context) {
    App* app = context;
    FuriString* nameItemLabel = furi_string_alloc_set("Entry Label");
    FuriString* usernameItemLabel = furi_string_alloc_set("Username");
    FuriString* passwordItemLabel = furi_string_alloc_set("Password");

    if(!app->old_password_label_buffer) {
        set_current_credential_buffers(app);
    }

    app->in_edit_mode = true;

    if(app->new_password_label_buffer) {
        furi_string_cat(nameItemLabel, "            *****");
    }
    if(app->new_password_username_buffer) {
        furi_string_cat(usernameItemLabel, "               *****");
    }
    if(app->new_password_buffer) {
        furi_string_cat(passwordItemLabel, "               *****");
    }

    submenu_reset(app->submenu);
    submenu_set_header(app->submenu, "Edit Password Entry");
    submenu_add_item(
        app->submenu,
        furi_string_get_cstr(nameItemLabel),
        FlipLockPasswordEditItemLabel,
        fliplock_password_edit_item_callback,
        app);
    submenu_add_item(
        app->submenu,
        furi_string_get_cstr(usernameItemLabel),
        FlipLockPasswordEditItemUsername,
        fliplock_password_edit_item_callback,
        app);
    submenu_add_item(
        app->submenu,
        furi_string_get_cstr(passwordItemLabel),
        FlipLockPasswordEditItemPassword,
        fliplock_password_edit_item_callback,
        app);
    submenu_add_item(
        app->submenu,
        "Save Changes",
        FlipLockPasswordEditItemSave,
        fliplock_password_edit_item_callback,
        app);

    view_dispatcher_switch_to_view(
        app->view_dispatcher, FlipLockModules_Submenu);

    furi_string_free(nameItemLabel);
    furi_string_free(usernameItemLabel);
    furi_string_free(passwordItemLabel);
}

/**
 * @brief Process a scene-manager event and report whether the event was consumed.
 *
 * @param context Shared application or callback context used to access FlipLock state and services.
 * @param event Scene or input event delivered for processing.
 * @return True when the operation succeeds or event is consumed; false otherwise.
 */
bool fliplock_password_edit_on_event(
    void* context,
    SceneManagerEvent event) {
    App* app = context;
    bool consumed = false;

    switch(event.type) {
    case SceneManagerEventTypeBack:
        if(credentials_have_been_changed(app)) {
            scene_manager_next_scene(
                app->scene_manager, FlipLockScene_UnsavedChanges);
            consumed = true;
        } else {
            fliplock_edit_reset_all_buffers(app);
        }

        break;
    case SceneManagerEventTypeCustom:
        switch(event.event) {
        case FlipLockPasswordEditEventGoToFileNameEntry:
            scene_manager_next_scene(
                app->scene_manager, FlipLockScene_PasswordNameEntry);
            consumed = true;
            break;
        case FlipLockPasswordEditEventGoToUsernameEntry:
            scene_manager_next_scene(
                app->scene_manager, FlipLockScene_UsernameGeneration);
            consumed = true;
            break;
        case FlipLockPasswordEditEventGoToPasswordEntry:
            scene_manager_next_scene(
                app->scene_manager, FlipLockScene_PasswordGeneration);
            consumed = true;
            break;
        case FlipLockPasswordEditEventSaveChanges:
            if(credentials_have_been_changed(app)) {
                FURI_LOG_D(
                    FLIPLOCK_PASSWORD_EDIT_SCENE_FLAG,
                    "Saving changes to %s",
                    app->new_password_label_buffer);
                if(!change_password_entry_data(app)) {
                    FURI_LOG_E(
                        FLIPLOCK_PASSWORD_EDIT_SCENE_FLAG,
                        "Failed to save changes to %s",
                        app->new_password_label_buffer);
                }
            } else {
                FURI_LOG_D(
                    FLIPLOCK_PASSWORD_EDIT_SCENE_FLAG,
                    "No changes to save for %s",
                    app->new_password_label_buffer);
            }

            fliplock_edit_reset_all_buffers(app);
            scene_manager_previous_scene(app->scene_manager);
            consumed = true;
            break;
        default:
            break;
        }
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
void fliplock_password_edit_on_exit(void* context) {
    App* app = context;

    submenu_reset(app->submenu);
}
