#include "../paxton_app.h"

void paxton_scene_fob_on_enter(void* context) {
    PaxtonApp* app = context;

    const bool saved = paxton_app_is_saved(app);
    const char* export_label = app->info.has_em4100 ? "Export" : NULL;

    app->screen = (PaxtonScreen){
        .kind = app->info.number[0] ? PaxtonScreenFob : PaxtonScreenMessage,
        .message = PaxtonMessageNoNumber,
        .fob = app->fob,
        .info = app->info,
        .keys = {.left = "Back", .ok = saved ? export_label : "Save", .right = "More"},
    };
    paxton_app_show(app);
}

bool paxton_scene_fob_on_event(void* context, SceneManagerEvent event) {
    PaxtonApp* app = context;

    // Back goes past the read, but a fob opened from the list goes back to the list
    if(event.type == SceneManagerEventTypeBack ||
       (event.type == SceneManagerEventTypeCustom && event.event == PaxtonEventLeft)) {
        static const uint32_t way_back[] = {PaxtonSceneSaved, PaxtonSceneStart};
        scene_manager_search_and_switch_to_previous_scene_one_of(
            app->scene_manager, way_back, COUNT_OF(way_back));
        return true;
    }
    if(event.type != SceneManagerEventTypeCustom) return false;

    if(event.event == PaxtonEventRight) {
        scene_manager_set_scene_state(app->scene_manager, PaxtonSceneMore, 0);
        scene_manager_next_scene(app->scene_manager, PaxtonSceneMore);
        return true;
    }
    if(event.event == PaxtonEventOk) {
        if(paxton_app_is_saved(app)) {
            paxton_app_export(app);
        } else {
            scene_manager_next_scene(app->scene_manager, PaxtonSceneSaveName);
        }
        return true;
    }
    return false;
}

void paxton_scene_fob_on_exit(void* context) {
    UNUSED(context);
}
