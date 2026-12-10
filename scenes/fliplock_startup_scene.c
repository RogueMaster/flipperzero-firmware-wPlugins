#include "fliplock_startup_scene.h"

#define FLIPLOCK_STARTUP_DEBUG_FLAG "Startup"

void fliplock_startup_button_callback(
    GuiButtonType result,
    InputType type,
    void* context) {
    FURI_LOG_D(FLIPLOCK_STARTUP_DEBUG_FLAG, "Back event called");
    App* app = context;
    // Act on release rather than press so a held button does not emit immediately.
    if(result == GuiButtonTypeRight && type == InputTypeRelease) {
        scene_manager_handle_custom_event(
            app->scene_manager, FlipLockStartupViewPasswordsEvent);
    }
}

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

void fliplock_startup_on_exit(void* context) {
    App* app = context;
    widget_reset(app->widget);
}
