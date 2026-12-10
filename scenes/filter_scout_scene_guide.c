#include "../filter_scout_i.h"

// One folder per reader family, so IronLogic can join Vizit later
enum {
    GuideRowVizit,
};

void filter_scout_scene_guide_on_enter(void* context) {
    FilterScoutApp* app = context;
    scout_menu_reset(app->menu, "Filter guide", NULL);
    scout_menu_add(app->menu, ScoutGlyphFolder, "Vizit", "RF 3.1");
    scout_menu_set_selected(
        app->menu, scene_manager_get_scene_state(app->scene_manager, FilterScoutSceneGuide));
    view_dispatcher_switch_to_view(app->view_dispatcher, FilterScoutViewMenu);
}

bool filter_scout_scene_guide_on_event(void* context, SceneManagerEvent event) {
    FilterScoutApp* app = context;
    if(event.type != SceneManagerEventTypeCustom || event.event != GuideRowVizit) return false;

    scene_manager_set_scene_state(app->scene_manager, FilterScoutSceneGuide, event.event);
    scene_manager_next_scene(app->scene_manager, FilterScoutSceneGuideVizit);
    return true;
}

void filter_scout_scene_guide_on_exit(void* context) {
    UNUSED(context);
}
