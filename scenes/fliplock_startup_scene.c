#include "fliplock_startup_scene.h"

#define FLIPLOCK_STARTUP_DEBUG_FLAG "Startup"

/**
 * @brief Handle the callback result and update scene state or emit a scene event.
 *
 * @param result User-selected dialog or GUI result.
 * @param type Input or GUI event type accompanying the callback.
 * @param context Shared application or callback context used to access FlipLock state and services.
 * @return None.
 */
void fliplock_startup_button_callback(
    GuiButtonType result,
    InputType type,
    void* context) {
    FURI_LOG_D(FLIPLOCK_STARTUP_DEBUG_FLAG, "Back event called");
    App* app = context;
    if(result == GuiButtonTypeRight && type == InputTypeRelease) {
        scene_manager_handle_custom_event(
            app->scene_manager, FlipLockStartupViewPasswordsEvent);
    }
}

/**
 * @brief Initialize and display this scene and its scene-specific UI state.
 *
 * @param context Shared application or callback context used to access FlipLock state and services.
 * @return None.
 */
void fliplock_startup_on_enter(void* context) {
    App* app = context;

    widget_reset(app->widget);
    widget_add_icon_element(
        app->widget, 15, 19, &I_FlipLock_Icon_Big_30x30);
    widget_add_icon_element(
        app->widget, 0, 47, &I_FlipLock_Startup_Button_Icon_128x17);
    widget_add_icon_element(
        app->widget, 0, 0, &I_FlipLock_Top_Banner_128x30);
    widget_add_string_element(
        app->widget,
        77,
        14,
        AlignLeft,
        AlignCenter,
        FontPrimary,
        "FlipLock");
    widget_add_string_element(
        app->widget,
        55,
        30,
        AlignLeft,
        AlignCenter,
        FontSecondary,
        "Virtual Password");
    widget_add_string_element(
        app->widget,
        70,
        42,
        AlignLeft,
        AlignCenter,
        FontSecondary,
        "Notebook");
    widget_add_button_element(
        app->widget,
        GuiButtonTypeRight,
        "Browse Passwords",
        fliplock_startup_button_callback,
        app);
    view_dispatcher_switch_to_view(
        app->view_dispatcher, FlipLockModules_Widget);
}

/**
 * @brief Process a scene-manager event and report whether the event was consumed.
 *
 * @param context Shared application or callback context used to access FlipLock state and services.
 * @param event Scene or input event delivered for processing.
 * @return True when the operation succeeds or event is consumed; false otherwise.
 */
bool fliplock_startup_on_event(void* context, SceneManagerEvent event) {
    App* app = context;
    bool consumed = false;

    switch(event.type) {
    case SceneManagerEventTypeCustom:
        switch(event.event) {
        case FlipLockStartupViewPasswordsEvent:
            scene_manager_next_scene(
                app->scene_manager, FlipLockScene_PasswordBrowser);
            consumed = true;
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
void fliplock_startup_on_exit(void* context) {
    App* app = context;
    widget_reset(app->widget);
}
