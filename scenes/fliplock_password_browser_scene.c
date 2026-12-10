#include "fliplock_password_browser_scene.h"

#define FLIPLOCK_PASSWORD_BROWSER_SCENE_TAG "PSWRD_BROWSER_SCENE"

/**
 * @brief Handle the callback result and update scene state or emit a scene event.
 *
 * @param event Scene or input event delivered for processing.
 * @param context Shared application or callback context used to access FlipLock state and services.
 * @return None.
 */
void fliplock_password_browser_scene_callback(
    FlipLockPswrdBrowserEvent event,
    void* context) {
    App* app = context;
    FlipLockPswrdBrowserItemType selected_type =
        fliplock_pswrd_browser_get_selected_type(app->password_browser);
    uint32_t action_selected =
        fliplock_pswrd_browser_get_action_selected(app->password_browser);
    FURI_LOG_D(FLIPLOCK_DEBUG_LOG_TAG, "Processing brower event");
    FURI_LOG_D(
        FLIPLOCK_DEBUG_LOG_TAG, "Action Selected: %ld", action_selected);
    FURI_LOG_D(FLIPLOCK_PASSWORD_BROWSER_SCENE_TAG, "Event Id: %d", event);

    switch(event) {
    case FlipLockPswrdBrowserEventEnter:
        FURI_LOG_D(
            FLIPLOCK_PASSWORD_BROWSER_SCENE_TAG, "Enter event called");
        switch(selected_type) {
        case FlipLockPswrdBrowserItemUp:
            scene_manager_handle_custom_event(
                app->scene_manager,
                FlipLockPasswordBrowserEventGoUpFolder);
            break;
        case FlipLockPswrdBrowserItemFolder:
            scene_manager_handle_custom_event(
                app->scene_manager,
                FlipLockPasswordBrowserEventEnterFolder);
            break;
        default:
            break;
        }
        break;
    case FlipLockPswrdBrowserEventBack:
        FURI_LOG_D(
            FLIPLOCK_PASSWORD_BROWSER_SCENE_TAG, "Back event called");
        if(!app->at_root_path &&
           !fliplock_pswrd_browser_is_action_menu_open(
               app->password_browser)) {
            scene_manager_handle_custom_event(
                app->scene_manager,
                FlipLockPasswordBrowserEventGoUpFolder);
            break;
        }
        break;
    case FlipLockPswrdBrowserEventOpenActionMenu:
        FURI_LOG_D(
            FLIPLOCK_DEBUG_LOG_TAG, "Open Action menu event called");
        break;
    case FlipLockPswrdBrowserEventSelectAction:
        FURI_LOG_D(
            FLIPLOCK_PASSWORD_BROWSER_SCENE_TAG,
            "Select action event called");
        if(!fliplock_pswrd_browser_is_action_menu_open(
               app->password_browser)) {
            break;
        }
        if(selected_type == FlipLockPswrdBrowserItemPassword) {
            switch(action_selected) {
            case FlipLockPswrdBrowserActionEdit:
                scene_manager_handle_custom_event(
                    app->scene_manager,
                    FlipLockPasswordBrowserEventEditPasswordRequest);
                break;
            case FlipLockPswrdBrowserActionInject:
                scene_manager_handle_custom_event(
                    app->scene_manager,
                    FlipLockPasswordBrowserEventInjectPasswordRequest);
                break;
            case FlipLockPswrdBrowserActionView:
                scene_manager_handle_custom_event(
                    app->scene_manager,
                    FlipLockPasswordBrowserEventViewPasswordRequest);
                break;
            case FlipLockPswrdBrowserActionDelete:
                scene_manager_handle_custom_event(
                    app->scene_manager,
                    FlipLockPasswordBrowserEventDeletePasswordRequest);
                break;
            default:
                break;
            }
            break;
        } else if(selected_type == FlipLockPswrdBrowserItemAdd) {
            switch(action_selected) {
            case FlipLockPswrdBrowserCreateFolder:
                scene_manager_handle_custom_event(
                    app->scene_manager,
                    FlipLockPasswordBrowserEventCreateFolderRequest);
                break;
            case FlipLockPswrdBrowserCreatePassword:
                scene_manager_handle_custom_event(
                    app->scene_manager,
                    FlipLockPasswordBrowserEventCreatePasswordRequest);
                break;
            default:
                break;
            }
            break;
        } else if(selected_type == FlipLockPswrdBrowserItemFolder) {
            switch(action_selected) {
            case FlipLockPswrdBrowserFolderActionOpen:
                scene_manager_handle_custom_event(
                    app->scene_manager,
                    FlipLockPasswordBrowserEventEnterFolder);
                break;
            case FlipLockPswrdBrowserFolderActionRename:
                scene_manager_handle_custom_event(
                    app->scene_manager,
                    FlipLockPasswordBrowserEventRenameFolderRequest);
                break;
            case FlipLockPswrdBrowserFolderActionDelete:
                scene_manager_handle_custom_event(
                    app->scene_manager,
                    FlipLockPasswordBrowserEventDeleteFolderRequest);
                break;
            default:
                break;
            }
            break;
        }
        break;
    case FlipLockPswrdBrowserEventCloseActionMenu:
        FURI_LOG_D(
            FLIPLOCK_PASSWORD_BROWSER_SCENE_TAG,
            "Close action menu event called");
        app->action_menu_just_closed = true;
        break;
    default:
        break;
    }
}

/**
 * @brief Implement fliplock_password_browser_load_contents behavior for the FlipLock application.
 *
 * @param context Shared application or callback context used to access FlipLock state and services.
 * @return None.
 */
void fliplock_password_browser_load_contents(void* context) {
    App* app = context;
    FURI_LOG_D(
        FLIPLOCK_DEBUG_LOG_TAG, "Loading password browser contents");
    if(!storage_dir_exists(
           app->storage,
           furi_string_get_cstr(app->current_display_path))) {
        FURI_LOG_E(
            FLIPLOCK_PASSWORD_BROWSER_SCENE_TAG,
            "Dir path does not exist: %s",
            furi_string_get_cstr(app->current_display_path));
        return;
    }
    if(!storage_dir_open(
           app->storage_file,
           furi_string_get_cstr(app->current_display_path))) {
        // Handle error opening directory
        FURI_LOG_E(
            FLIPLOCK_PASSWORD_BROWSER_SCENE_TAG,
            "Failed to open %s",
            furi_string_get_cstr(app->current_display_path));
        storage_dir_close(app->storage_file);
        return;
    }

    FileInfo* file_info = malloc(sizeof(FileInfo));
    char* entry_name = malloc(FLIPLOCK_PASSWORD_BROWSER_LABEL_SIZE);
    while(storage_dir_read(
        app->storage_file,
        file_info,
        entry_name,
        FLIPLOCK_PASSWORD_BROWSER_LABEL_SIZE)) {
        FURI_LOG_D(
            FLIPLOCK_PASSWORD_BROWSER_SCENE_TAG, "loading %s", entry_name);
        if(file_info_is_dir(file_info)) {
            fliplock_pswrd_browser_add_item(
                app->password_browser,
                FlipLockPswrdBrowserItemFolder,
                entry_name,
                FLIPLOCK_PSWRD_BROWSER_ICON_NONE);
        } else {
            fliplock_pswrd_browser_add_item(
                app->password_browser,
                FlipLockPswrdBrowserItemPassword,
                entry_name,
                FLIPLOCK_PSWRD_BROWSER_ICON_NONE);
        }
    }
    free(file_info);
    free(entry_name);

    storage_dir_close(app->storage_file);
}

/**
 * @brief Initialize and display this scene and its scene-specific UI state.
 *
 * @param context Shared application or callback context used to access FlipLock state and services.
 * @return None.
 */
void fliplock_password_browser_on_enter(void* context) {
    App* app = context;
    FURI_LOG_D(FLIPLOCK_DEBUG_LOG_TAG, "Entered password browser scene");
    fliplock_pswrd_browser_reset(app->password_browser);
    fliplock_pswrd_browser_set_has_parent(
        app->password_browser,
        furi_string_cmp(app->current_display_path, app->root_path));

    fliplock_pswrd_browser_set_callback(
        app->password_browser,
        fliplock_password_browser_scene_callback,
        context);

    FURI_LOG_D(
        FLIPLOCK_PASSWORD_BROWSER_SCENE_TAG,
        "Has parent: %b",
        fliplock_pswrd_browser_get_has_parent(app->password_browser));
    if(!app->at_root_path) {
        fliplock_pswrd_browser_add_item(
            app->password_browser,
            FlipLockPswrdBrowserItemUp,
            "..",
            FLIPLOCK_PSWRD_BROWSER_ICON_NONE);
    }
    fliplock_password_browser_load_contents(app);
    if(furi_string_equal(app->current_display_path, app->root_path)) {
        fliplock_pswrd_browser_set_header(
            app->password_browser, "Password Library");
    } else {
        fliplock_pswrd_browser_set_header(
            app->password_browser,
            furi_string_get_cstr(app->current_display_path));
    }
    fliplock_pswrd_browser_add_item(
        app->password_browser,
        FlipLockPswrdBrowserItemAdd,
        "Add",
        FLIPLOCK_PSWRD_BROWSER_ICON_NONE);

    view_dispatcher_switch_to_view(
        app->view_dispatcher, FlipLockModules_PasswordBrowser);
}

/**
 * @brief Process a scene-manager event and report whether the event was consumed.
 *
 * @param context Shared application or callback context used to access FlipLock state and services.
 * @param event Scene or input event delivered for processing.
 * @return True when the operation succeeds or event is consumed; false otherwise.
 */
bool fliplock_password_browser_on_event(
    void* context,
    SceneManagerEvent event) {
    App* app = context;
    bool consumed = false;
    FuriString* new_display_path = NULL;
    FuriString* upper_directory_path = NULL;
    char* selected_label =
        fliplock_pswrd_browser_get_selected_label(app->password_browser);

    switch(event.type) {
    case SceneManagerEventTypeBack:
        if(fliplock_pswrd_browser_is_action_menu_open(
               app->password_browser)) {
            consumed = true;
        }
        if(app->action_menu_just_closed) {
            consumed = true;
            app->action_menu_just_closed = false;
        }
        break;
    case SceneManagerEventTypeCustom:
        switch(event.event) {
        case FlipLockPasswordBrowserEventEnterFolder:
            new_display_path = furi_string_alloc();
            furi_string_cat(new_display_path, app->current_display_path);
            path_append(new_display_path, selected_label);
            furi_string_set(app->current_display_path, new_display_path);
            app->at_root_path = false;
            fliplock_password_browser_on_enter(context);
            consumed = true;
            break;
        case FlipLockPasswordBrowserEventGoUpFolder:
            if(app->at_root_path) {
                consumed = true;
                break;
            }
            upper_directory_path = furi_string_alloc();
            path_extract_dirname(
                furi_string_get_cstr(app->current_display_path),
                upper_directory_path);
            furi_string_set(
                app->current_display_path, upper_directory_path);
            if(furi_string_equal(
                   app->current_display_path, app->root_path)) {
                app->at_root_path = true;
            }
            fliplock_password_browser_on_enter(context);
            consumed = true;
            break;
        case FlipLockPasswordBrowserEventCreateFolderRequest:
            FURI_LOG_D(
                FLIPLOCK_PASSWORD_BROWSER_SCENE_TAG,
                "Create Folder request made");
            scene_manager_next_scene(
                app->scene_manager, FlipLockScene_NewFolderEntry);
            consumed = true;
            break;
        case FlipLockPasswordBrowserEventCreatePasswordRequest:
            FURI_LOG_D(
                FLIPLOCK_PASSWORD_BROWSER_SCENE_TAG,
                "Create password request made");
            scene_manager_next_scene(
                app->scene_manager, FlipLockScene_PasswordEntry);
            consumed = true;
            break;
        case FlipLockPasswordBrowserEventEditPasswordRequest:
            FURI_LOG_D(
                FLIPLOCK_PASSWORD_BROWSER_SCENE_TAG,
                "Open Edit Request made");
            app->current_password_label = strdup(selected_label);
            scene_manager_next_scene(
                app->scene_manager, FlipLockScene_PasswordEdit);
            consumed = true;
            break;
        case FlipLockPasswordBrowserEventRenameFolderRequest:
            app->new_folder_label_buffer = strdup(selected_label);
            app->old_folder_label_buffer = strdup(selected_label);
            scene_manager_next_scene(
                app->scene_manager, FlipLocKScene_RenameFolder);
            consumed = true;
            break;
        case FlipLockPasswordBrowserEventInjectPasswordRequest:
            FURI_LOG_D(
                FLIPLOCK_PASSWORD_BROWSER_SCENE_TAG,
                "Open Inject request made");
            app->current_password_label = strdup(selected_label);
            scene_manager_next_scene(
                app->scene_manager, FlipLockScene_PasswordInjection);
            consumed = true;
            break;
        case FlipLockPasswordBrowserEventViewPasswordRequest:
            FURI_LOG_D(
                FLIPLOCK_PASSWORD_BROWSER_SCENE_TAG,
                "Open View request made");
            app->current_password_label = strdup(selected_label);
            scene_manager_next_scene(
                app->scene_manager, FlipLockScene_PasswordInfo);
            consumed = true;
            break;
        case FlipLockPasswordBrowserEventDeletePasswordRequest:
            FURI_LOG_D(
                FLIPLOCK_PASSWORD_BROWSER_SCENE_TAG,
                "Open Delete request made");
            app->current_password_label = strdup(selected_label);
            scene_manager_next_scene(
                app->scene_manager,
                FlipLockScene_DeletePasswordConfirmation);
            consumed = true;
            break;
        case FlipLockPasswordBrowserEventDeleteFolderRequest:
            FURI_LOG_D(
                FLIPLOCK_PASSWORD_BROWSER_SCENE_TAG,
                "Open Delete request made");
            app->old_folder_label_buffer = strdup(selected_label);
            scene_manager_next_scene(
                app->scene_manager,
                FlipLockScene_DeleteFolderConfirmation);
            consumed = true;
            break;
        default:
            break;
        }
        break;
    default:
        break;
    }

    if(new_display_path) {
        furi_string_free(new_display_path);
    }
    if(upper_directory_path) {
        furi_string_free(upper_directory_path);
    }

    return consumed; // event not handled
}

/**
 * @brief Clean up and reset resources owned by this scene.
 *
 * @param context Shared application or callback context used to access FlipLock state and services.
 * @return None.
 */
void fliplock_password_browser_on_exit(void* context) {
    FURI_LOG_D(
        FLIPLOCK_PASSWORD_BROWSER_SCENE_TAG,
        "Leaving password browser scene");
    App* app = context;
    fliplock_pswrd_browser_reset(app->password_browser);
}
