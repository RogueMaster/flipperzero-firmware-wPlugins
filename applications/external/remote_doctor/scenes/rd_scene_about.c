#include "../remote_doctor_i.h"

void rd_scene_about_on_enter(void* context) {
    RemoteDoctorApp* app = context;
    widget_reset(app->widget);
    widget_add_text_scroll_element(
        app->widget,
        0,
        0,
        128,
        64,
        "\e#Remote Doctor\n"
        "Checks if an infrared\n"
        "remote still works well.\n\n"
        "Button test: press each\n"
        "button once. Codes show\n"
        "protocol, address and\n"
        "command in hex. A press\n"
        "that cannot be read is\n"
        "garbled.\n\n"
        "Hold test: hold one\n"
        "button for 3 seconds.\n"
        "It counts frames and\n"
        "garbled ones, and checks\n"
        "repeat gap and timing\n"
        "against the protocol.\n\n"
        "\e#Why only a guess\n"
        "The Flipper's receiver\n"
        "only sees light or no\n"
        "light. It cannot measure\n"
        "how strong the LED is,\n"
        "so the verdict is a hint,\n"
        "not a measurement.\n\n"
        "Garbled presses on some\n"
        "buttons point at worn\n"
        "contacts. Garbled frames,\n"
        "drifting timing or\n"
        "repeats that stop early\n"
        "often mean a weak\n"
        "battery. Repeats also\n"
        "stop when the button is\n"
        "let go too soon.\n\n"
        "Test from 1 to 2 meters:\n"
        "a weak remote fails\n"
        "first with distance.\n\n"
        "It only listens. It\n"
        "never transmits and\n"
        "saves nothing. Demo\n"
        "remotes use made-up\n"
        "signals.\n\n"
        "MIT licensed.");
    view_dispatcher_switch_to_view(app->view_dispatcher, RdViewIdWidget);
}

bool rd_scene_about_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

void rd_scene_about_on_exit(void* context) {
    RemoteDoctorApp* app = context;
    widget_reset(app->widget);
}
