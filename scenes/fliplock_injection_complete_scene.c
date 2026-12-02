#include "fliplock_injection_complete_scene.h"

void fliplock_injection_complete_result_callback(
    DialogExResult result,
    void* context) {
    App* app = context;

    switch(result) {
    case DialogExResultCenter:
        scene_manager_handle_custom_event(
            app->scene_manager, FlipLockInjectionCompleteEventContinue);
        break;
    default:
        break;
    }
}

void fliplock_injection_complete_on_enter(void* context) {
    App* app = context;

    notification_message(app->notifier, &vibro_pulse_sequence);

    dialog_ex_reset(app->dialog);
    dialog_ex_set_header(
        app->dialog,
        "Injection Complete!",
        64U,
        32U,
        AlignCenter,
        AlignCenter);
    dialog_ex_set_center_button_text(app->dialog, "Continue");
    dialog_ex_set_result_callback(
        app->dialog, fliplock_injection_complete_result_callback);
    dialog_ex_set_context(app->dialog, app);

    view_dispatcher_switch_to_view(
        app->view_dispatcher, FlipLockModules_Dialog);
}

bool fliplock_injection_complete_on_event(
    void* context,
    SceneManagerEvent event) {
    App* app = context;
    bool consumed = false;

    switch(event.type) {
    case SceneManagerEventTypeBack:
        scene_manager_search_and_switch_to_previous_scene(
            app->scene_manager, FlipLockScene_PasswordBrowser);
        consumed = true;
        break;
    case SceneManagerEventTypeCustom:
        switch(event.event) {
        case FlipLockInjectionCompleteEventContinue:
            scene_manager_search_and_switch_to_previous_scene(
                app->scene_manager, FlipLockScene_PasswordBrowser);
            consumed = true;
            break;
        default:
            break;
        }
        break;
    default:
        break;
    }

    return consumed;
}

void fliplock_injection_complete_on_exit(void* context) {
    App* app = context;

    dialog_ex_reset(app->dialog);
}
