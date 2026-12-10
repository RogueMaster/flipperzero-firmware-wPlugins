#include "fliplock_password_injection_scene.h"

/**
 * @brief Read a credential file and store its username and password temporarily.
 *
 * @param context Shared application or callback context used to access FlipLock state and services.
 * @return None.
 */
void read_password_credentials_and_set_to_buffer(void* context) {
    App* app = context;
    char* credentials_buff = malloc(
        FLIPLOCK_USERNAME_MAX_SIZE + FLIPLOCK_PASSWORD_MAX_SIZE + 2);
    FuriString* file_path =
        furi_string_alloc_set(app->current_display_path);
    FuriString* username = furi_string_alloc();
    FuriString* password = furi_string_alloc();
    path_append(file_path, app->current_password_label);

    if(!storage_file_open(
           app->storage_file,
           furi_string_get_cstr(file_path),
           FSAM_READ,
           FSOM_OPEN_EXISTING)) {
        FURI_LOG_E(
            FLIPLOCK_PASWORD_INJECTION_FLAG,
            "Failed to open %s",
            furi_string_get_cstr(file_path));
        free(credentials_buff);
        furi_string_free(file_path);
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
    free(credentials_buff);
    furi_string_free(file_path);
    furi_string_free(username);
    furi_string_free(password);
    furi_string_free(credentialsFS);
    storage_file_close(app->storage_file);
}

/**
 * @brief Handle the callback result and update scene state or emit a scene event.
 *
 * @param context Shared application or callback context used to access FlipLock state and services.
 * @param index Selected item or callback action index.
 * @return None.
 */
void fliplock_password_injection_item_callback(
    void* context,
    uint32_t index) {
    App* app = context;

    switch(index) {
    case FlipLockPasswordInjectionItemInjectBoth:
        scene_manager_handle_custom_event(
            app->scene_manager,
            FlipLockPasswordInjectionEventInjectBothRequest);
        break;
    case FlipLockPasswordInjectionItemInjectUsername:
        scene_manager_handle_custom_event(
            app->scene_manager,
            FlipLockPasswordInjectionEventInjectUsernameRequest);
        break;
    case FlipLockPasswordInjectionItemInjectPassword:
        scene_manager_handle_custom_event(
            app->scene_manager,
            FlipLockPasswordInjectionEventInjectPasswordRequest);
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
void fliplock_password_injection_on_enter(void* context) {
    App* app = context;

    submenu_reset(app->submenu);
    submenu_set_header(app->submenu, "Inject Options");
    submenu_add_item(
        app->submenu,
        "Inject Both",
        FlipLockPasswordInjectionItemInjectBoth,
        fliplock_password_injection_item_callback,
        app);
    submenu_add_item(
        app->submenu,
        "Inject Username",
        FlipLockPasswordInjectionItemInjectUsername,
        fliplock_password_injection_item_callback,
        app);
    submenu_add_item(
        app->submenu,
        "Inject Password",
        FlipLockPasswordInjectionItemInjectPassword,
        fliplock_password_injection_item_callback,
        app);

    view_dispatcher_switch_to_view(
        app->view_dispatcher, FlipLockModules_Submenu);
}

/**
 * @brief Process a scene-manager event and report whether the event was consumed.
 *
 * @param context Shared application or callback context used to access FlipLock state and services.
 * @param event Scene or input event delivered for processing.
 * @return True when the operation succeeds or event is consumed; false otherwise.
 */
bool fliplock_password_injection_on_event(
    void* context,
    SceneManagerEvent event) {
    App* app = context;
    bool consumed = false;

    switch(event.type) {
    case SceneManagerEventTypeBack:
        if(app->current_password_label) {
            free(app->current_password_label);
            app->current_password_label = NULL;
        }
        if(app->inject_buffer) {
            free(app->inject_buffer);
            app->inject_buffer = NULL;
            app->inject_buffer_size = 0;
        }
        break;
    case SceneManagerEventTypeCustom:
        switch(event.event) {
        case FlipLockPasswordInjectionEventInjectBothRequest:
            FURI_LOG_D(
                FLIPLOCK_PASWORD_INJECTION_FLAG,
                "Inject Both request made");

            read_password_credentials_and_set_to_buffer(app);
            FURI_LOG_D(
                FLIPLOCK_PASWORD_INJECTION_FLAG,
                "Read username: %s",
                app->old_password_username_buffer);
            FURI_LOG_D(
                FLIPLOCK_PASWORD_INJECTION_FLAG,
                "Read password: %s",
                app->old_password_buffer);
            app->inject_buffer_size = 2;
            app->inject_buffer =
                malloc(sizeof(char*) * app->inject_buffer_size);
            app->inject_buffer[0] =
                strdup(app->old_password_username_buffer);
            app->inject_buffer[1] = strdup(app->old_password_buffer);

            scene_manager_next_scene(
                app->scene_manager, FlipLockScene_InjectionProgress);
            consumed = true;
            break;
        case FlipLockPasswordInjectionEventInjectUsernameRequest:
            read_password_credentials_and_set_to_buffer(app);
            app->inject_buffer_size = 1;
            app->inject_buffer = malloc(sizeof(char*));
            app->inject_buffer[0] =
                strdup(app->old_password_username_buffer);

            scene_manager_next_scene(
                app->scene_manager, FlipLockScene_InjectionProgress);
            consumed = true;
            break;
        case FlipLockPasswordInjectionEventInjectPasswordRequest:
            read_password_credentials_and_set_to_buffer(app);
            app->inject_buffer_size = 1;
            app->inject_buffer = malloc(sizeof(char*));
            app->inject_buffer[0] = strdup(app->old_password_buffer);

            scene_manager_next_scene(
                app->scene_manager, FlipLockScene_InjectionProgress);
            consumed = true;
            break;
        }
        break;
    default:
        break;
    }

    if(app->old_password_username_buffer) {
        free(app->old_password_username_buffer);
        app->old_password_username_buffer = NULL;
    }
    if(app->old_password_buffer) {
        free(app->old_password_buffer);
        app->old_password_buffer = NULL;
    }

    return consumed;
}

/**
 * @brief Clean up and reset resources owned by this scene.
 *
 * @param context Shared application or callback context used to access FlipLock state and services.
 * @return None.
 */
void fliplock_password_injection_on_exit(void* context) {
    App* app = context;

    submenu_reset(app->submenu);
}
