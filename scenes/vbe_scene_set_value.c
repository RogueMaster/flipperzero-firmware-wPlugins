#include "../value_block_editor_i.h"

#include <stdio.h>

static void vbe_scene_set_value_callback(void* context, bool negative, uint64_t magnitude) {
    VbeApp* app = context;
    app->digit_negative = negative;
    app->digit_magnitude = magnitude;
    view_dispatcher_send_custom_event(app->view_dispatcher, VbeCustomEventDigitDone);
}

void vbe_scene_set_value_on_enter(void* context) {
    VbeApp* app = context;

    int32_t value = 0;
    vbe_session_value_get(app->session, app->edit_block, &value, NULL);
    if(value < 0) value = 0; // negatives can be shown but never created

    char title[24];
    snprintf(title, sizeof(title), "Set S%d B%d", app->edit_block >> 2, app->edit_block & 3);
    vbe_digit_input_setup(
        app->digit_input, title, false, (uint64_t)value, false, 0, (uint64_t)VBE_VALUE_MAX, 0);
    vbe_digit_input_set_callback(app->digit_input, vbe_scene_set_value_callback, app);

    vbe_switch_view(app, VbeViewDigitInput);
}

bool vbe_scene_set_value_on_event(void* context, SceneManagerEvent event) {
    VbeApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom && event.event == VbeCustomEventDigitDone) {
        vbe_session_value_set(app->session, app->edit_block, (int32_t)app->digit_magnitude);
        consumed = scene_manager_previous_scene(app->scene_manager);
    }
    return consumed;
}

void vbe_scene_set_value_on_exit(void* context) {
    VbeApp* app = context;
    vbe_digit_input_set_callback(app->digit_input, NULL, NULL);
}
