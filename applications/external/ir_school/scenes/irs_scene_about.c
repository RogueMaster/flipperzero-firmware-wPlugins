#include "../ir_school_i.h"

void irs_scene_about_on_enter(void* context) {
    IrSchoolApp* app = context;
    widget_reset(app->widget);
    widget_add_text_scroll_element(
        app->widget,
        0,
        0,
        128,
        64,
        "\e#IR School\n"
        "Point a TV remote at the\n"
        "Flipper and press a\n"
        "button. IR School shows\n"
        "what it sent and why.\n\n"
        "It only listens. It never\n"
        "transmits and saves\n"
        "nothing.\n\n"
        "The Fake TV is make-\n"
        "believe: it shows what a\n"
        "TV does with address,\n"
        "command and repeats.\n\n"
        "Examples and demo\n"
        "remotes use made-up\n"
        "codes.\n\n"
        "MIT licensed.");
    view_dispatcher_switch_to_view(app->view_dispatcher, IrsViewIdWidget);
}

bool irs_scene_about_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

void irs_scene_about_on_exit(void* context) {
    IrSchoolApp* app = context;
    widget_reset(app->widget);
}
