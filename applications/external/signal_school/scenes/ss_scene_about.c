#include "../signal_school_i.h"

void ss_scene_about_on_enter(void* context) {
    SignalSchoolApp* app = context;
    widget_reset(app->widget);
    widget_add_text_scroll_element(
        app->widget,
        0,
        0,
        128,
        64,
        "\e#Signal School\n"
        "Listens to Sub-GHz\n"
        "remotes and explains\n"
        "what it hears.\n\n"
        "It never transmits.\n\n"
        "Receiver is make-believe:\n"
        "it remembers used codes.\n"
        "A real one checks a\n"
        "counter instead.\n\n"
        "Use it only on your\n"
        "own devices.\n\n"
        "MIT licensed.");
    view_dispatcher_switch_to_view(app->view_dispatcher, SsViewIdWidget);
}

bool ss_scene_about_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

void ss_scene_about_on_exit(void* context) {
    SignalSchoolApp* app = context;
    widget_reset(app->widget);
}
