#include "fliplock_password_generation_scene.h"

void fliplock_password_generation_callback(void* context, uint32_t index) {
    App* app = context;

    switch(index) {
    case FlipLockPasswordGenerationItemEnterManually:
        scene_manager_handle_custom_event(
            app->scene_manager,
            FlipLockPasswordGenerationEventManualEntryRequest);
        break;
    case FlipLockPasswordGenerationItemGenerate:
        scene_manager_handle_custom_event(
            app->scene_manager,
            FlipLockPasswordGenerationEventGenerateRequest);
        break;
    default:
        break;
    }
}

void fliplock_password_generation_on_enter(void* context) {
    App* app = context;
    FuriString* manualString = furi_string_alloc_set("Enter Manually");
    FuriString* generateString = furi_string_alloc_set("Generate");

    submenu_reset(app->submenu);
    submenu_set_header(app->submenu, "Password");
    submenu_add_item(
        app->submenu,
        furi_string_get_cstr(manualString),
        FlipLockPasswordGenerationItemEnterManually,
        fliplock_password_generation_callback,
        app);
    submenu_add_item(
        app->submenu,
        furi_string_get_cstr(generateString),
        FlipLockPasswordGenerationItemGenerate,
        fliplock_password_generation_callback,
        app);

    view_dispatcher_switch_to_view(
        app->view_dispatcher, FlipLockModules_Submenu);

    furi_string_free(manualString);
    furi_string_free(generateString);
}

bool fliplock_password_generation_on_event(
    void* context,
    SceneManagerEvent event) {
    App* app = context;
    bool consumed = false;

    switch(event.type) {
    case SceneManagerEventTypeCustom:
        switch(event.event) {
        case FlipLockPasswordGenerationEventManualEntryRequest:
            scene_manager_next_scene(
                app->scene_manager, FlipLockScene_EnterPassword);
            consumed = true;
            break;
        case FlipLockPasswordGenerationEventGenerateRequest:
            scene_manager_next_scene(
                app->scene_manager,
                FlipLockScene_PasswordGenerationConfirmation);
            consumed = true;
            break;
        }
    default:
        break;
    }

    return consumed;
}

void fliplock_password_generation_on_exit(void* context) {
    App* app = context;

    submenu_reset(app->submenu);
}
