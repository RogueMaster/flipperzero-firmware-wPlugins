#include "fliplock_password_generation_result_scene.h"

void fliplock_password_generation_result_input_callback(
    DialogExResult result,
    void* context) {
    App* app = context;

    switch(result) {
    case DialogExResultCenter:
        scene_manager_handle_custom_event(
            app->scene_manager,
            FlipLockPasswordGenerationResultEventContinue);
        break;
    default:
        break;
    }
}

void fliplock_password_generation_result_on_enter(void* context) {
    App* app = context;

    dialog_ex_reset(app->dialog);
    dialog_ex_set_header(
        app->dialog, "Password", 64U, 12U, AlignCenter, AlignCenter);
    dialog_ex_set_text(
        app->dialog,
        app->new_password_buffer,
        64U,
        32U,
        AlignCenter,
        AlignCenter);
    dialog_ex_set_center_button_text(app->dialog, "Continue");
    dialog_ex_set_result_callback(
        app->dialog, fliplock_password_generation_result_input_callback);
    dialog_ex_set_context(app->dialog, app);

    view_dispatcher_switch_to_view(
        app->view_dispatcher, FlipLockModules_Dialog);
}

bool fliplock_password_generation_result_on_event(
    void* context,
    SceneManagerEvent event) {
    App* app = context;
    bool consumed = false;

    switch(event.type) {
    case SceneManagerEventTypeBack:
        if(app->in_edit_mode) {
            scene_manager_search_and_switch_to_previous_scene(
                app->scene_manager, FlipLockScene_PasswordEdit);
        } else {
            scene_manager_search_and_switch_to_previous_scene(
                app->scene_manager, FlipLockScene_PasswordEntry);
        }
        consumed = true;
        break;
    case SceneManagerEventTypeCustom:
        switch(event.event) {
        case FlipLockPasswordGenerationResultEventContinue:
            if(app->in_edit_mode) {
                scene_manager_search_and_switch_to_previous_scene(
                    app->scene_manager, FlipLockScene_PasswordEdit);
            } else {
                scene_manager_search_and_switch_to_previous_scene(
                    app->scene_manager, FlipLockScene_PasswordEntry);
            }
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

void fliplock_password_generation_result_on_exit(void* context) {
    App* app = context;

    dialog_ex_reset(app->dialog);
}
