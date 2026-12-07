#include "../value_block_editor_i.h"

static void vbe_scene_set_field_callback(void* context, bool negative, uint64_t magnitude) {
    VbeApp* app = context;
    app->digit_negative = negative;
    app->digit_magnitude = magnitude;
    view_dispatcher_send_custom_event(app->view_dispatcher, VbeCustomEventDigitDone);
}

void vbe_scene_set_field_on_enter(void* context) {
    VbeApp* app = context;
    const VbeField* f = &app->edit_field;

    VbeNum min, max;
    vbe_field_range(f, &min, &max);
    const VbeNum cur = vbe_session_field_get(app->session, f);

    vbe_digit_input_setup(
        app->digit_input,
        "Set field",
        cur.neg,
        cur.mag,
        f->is_signed,
        0,
        max.mag,
        f->is_signed ? min.mag : 0);
    vbe_digit_input_set_callback(app->digit_input, vbe_scene_set_field_callback, app);
    vbe_switch_view(app, VbeViewDigitInput);
}

bool vbe_scene_set_field_on_event(void* context, SceneManagerEvent event) {
    VbeApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom && event.event == VbeCustomEventDigitDone) {
        const VbeNum v = {app->digit_negative, app->digit_magnitude};
        vbe_session_field_set(app->session, &app->edit_field, v);
        consumed = scene_manager_previous_scene(app->scene_manager);
    }
    return consumed;
}

void vbe_scene_set_field_on_exit(void* context) {
    VbeApp* app = context;
    vbe_digit_input_set_callback(app->digit_input, NULL, NULL);
}
