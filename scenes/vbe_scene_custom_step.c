#include "../value_block_editor_i.h"

static void vbe_scene_custom_step_callback(void* context, bool negative, uint64_t magnitude) {
    VbeApp* app = context;
    app->digit_negative = negative;
    app->digit_magnitude = magnitude;
    view_dispatcher_send_custom_event(app->view_dispatcher, VbeCustomEventDigitDone);
}

void vbe_scene_custom_step_on_enter(void* context) {
    VbeApp* app = context;

    vbe_digit_input_setup(
        app->digit_input,
        "Custom step",
        false,
        app->settings.custom_step,
        false,
        VBE_STEP_MIN,
        VBE_STEP_MAX,
        0);
    vbe_digit_input_set_callback(app->digit_input, vbe_scene_custom_step_callback, app);

    vbe_switch_view(app, VbeViewDigitInput);
}

bool vbe_scene_custom_step_on_event(void* context, SceneManagerEvent event) {
    VbeApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom && event.event == VbeCustomEventDigitDone) {
        app->settings.custom_step = (uint32_t)app->digit_magnitude;
        app->settings.step_index = VBE_STEP_INDEX_CUSTOM;
        vbe_settings_save(app->storage, &app->settings);
        scene_manager_previous_scene(app->scene_manager);
        consumed = true;
    }

    return consumed;
}

void vbe_scene_custom_step_on_exit(void* context) {
    VbeApp* app = context;
    vbe_digit_input_set_callback(app->digit_input, NULL, NULL);
}
