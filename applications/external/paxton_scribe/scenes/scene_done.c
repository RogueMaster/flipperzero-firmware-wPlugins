#include "../paxton_app.h"

void paxton_scene_done_on_enter(void* context) {
    PaxtonApp* app = context;
    app->screen = (PaxtonScreen){
        .kind = PaxtonScreenMessage,
        .message = scene_manager_get_scene_state(app->scene_manager, PaxtonSceneDone),
        .keys = {.ok = "Done"},
    };
    paxton_app_show(app);
}

// Both ways out lead to the fob
bool paxton_scene_done_on_event(void* context, SceneManagerEvent event) {
    PaxtonApp* app = context;
    if(event.type == SceneManagerEventTypeBack ||
       (event.type == SceneManagerEventTypeCustom && event.event == PaxtonEventOk)) {
        scene_manager_search_and_switch_to_previous_scene(app->scene_manager, PaxtonSceneFob);
        return true;
    }
    return false;
}

void paxton_scene_done_on_exit(void* context) {
    UNUSED(context);
}
