#include "../paxton_app.h"

static const struct {
    const char* label;
    PaxtonScene scene;
} start_item[] = {
    {"Read", PaxtonSceneRead},
    {"Saved", PaxtonSceneSaved},
    {"About", PaxtonSceneAbout},
};

void paxton_scene_start_on_enter(void* context) {
    PaxtonApp* app = context;

    submenu_reset(app->submenu);
    submenu_set_header(app->submenu, "Paxton Scribe");
    for(size_t i = 0; i < COUNT_OF(start_item); i++) {
        submenu_add_item(app->submenu, start_item[i].label, i, paxton_app_submenu_callback, app);
    }
    submenu_set_selected_item(
        app->submenu, scene_manager_get_scene_state(app->scene_manager, PaxtonSceneStart));
    view_dispatcher_switch_to_view(app->view_dispatcher, PaxtonAppViewSubmenu);
}

bool paxton_scene_start_on_event(void* context, SceneManagerEvent event) {
    PaxtonApp* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;
    if(event.event >= COUNT_OF(start_item)) return false;

    scene_manager_set_scene_state(app->scene_manager, PaxtonSceneStart, event.event);
    scene_manager_next_scene(app->scene_manager, start_item[event.event].scene);
    return true;
}

void paxton_scene_start_on_exit(void* context) {
    UNUSED(context);
}
