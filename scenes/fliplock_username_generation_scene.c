#include "fliplock_username_generation_scene.h"

void fliplock_username_generation_item_callback(
    void* context,
    uint32_t index) {
    App* app = context;

    switch(index) {
    case FlipLockUsernameGenerationItemEnterManually:
        scene_manager_handle_custom_event(
            app->scene_manager,
            FlipLockUsernameGenerationEventManualEntryRequest);
        break;
    case FlipLockUsernameGenerationItemGenerate:
        scene_manager_handle_custom_event(
            app->scene_manager,
            FlipLockUsernameGenerationEventGenerateRequest);
        break;
    default:
        break;
    }
}

void fliplock_username_generation_on_enter(void* context) {
    App* app = context;
    FuriString* manualString = furi_string_alloc_set("Enter Manually");
    FuriString* generateString = furi_string_alloc_set("Generate");

    submenu_reset(app->submenu);
    submenu_set_header(app->submenu, "Username");
    submenu_add_item(
        app->submenu,
        furi_string_get_cstr(manualString),
        FlipLockUsernameGenerationItemEnterManually,
        fliplock_username_generation_item_callback,
        context);
    submenu_add_item(
        app->submenu,
        furi_string_get_cstr(generateString),
        FlipLockUsernameGenerationItemGenerate,
        fliplock_username_generation_item_callback,
        context);

    view_dispatcher_switch_to_view(
        app->view_dispatcher, FlipLockModules_Submenu);

    furi_string_free(manualString);
    furi_string_free(generateString);
}

bool fliplock_username_generation_on_event(
    void* context,
    SceneManagerEvent event) {
    App* app = context;
    bool consumed = false;

    switch(event.type) {
    case SceneManagerEventTypeCustom:
        switch(event.event) {
        case FlipLockUsernameGenerationEventManualEntryRequest:
            scene_manager_next_scene(
                app->scene_manager, FlipLockScene_EnterUsername);
            consumed = true;
            break;
        case FlipLockUsernameGenerationEventGenerateRequest:
            scene_manager_next_scene(
                app->scene_manager,
                FlipLockScene_UsernameGenerationConfirmation);
            consumed = true;
            break;
        }
        break;
    default:
        break;
    }

    return consumed;
}

void fliplock_username_generation_on_exit(void* context) {
    App* app = context;

    submenu_reset(app->submenu);
}
