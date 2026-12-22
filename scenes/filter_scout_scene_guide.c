#include "../filter_scout_i.h"

// One folder per reader family, then the UID page: the row is the ScoutReader, or
// ScoutReaderCount, kept as this scene's state
void filter_scout_scene_guide_on_enter(void* context) {
    FilterScoutApp* app = context;
    scout_menu_reset(app->menu, "Filter guide", NULL, NULL);
    for(size_t i = 0; i < ScoutReaderCount; i++) {
        scout_menu_add(app->menu, ScoutGlyphFolder, scout_kb_readers[i].name, "");
    }
    scout_menu_add(app->menu, ScoutGlyphInfo, "UID only", "");
    scout_menu_set_selected(
        app->menu, scene_manager_get_scene_state(app->scene_manager, FilterScoutSceneGuide));
    view_dispatcher_switch_to_view(app->view_dispatcher, FilterScoutViewMenu);
}

bool filter_scout_scene_guide_on_event(void* context, SceneManagerEvent event) {
    FilterScoutApp* app = context;
    if(event.type != SceneManagerEventTypeCustom || event.event > ScoutReaderCount) return false;

    scene_manager_set_scene_state(app->scene_manager, FilterScoutSceneGuide, event.event);
    // A folder opens on its first row
    const bool uid = event.event == ScoutReaderCount;
    const uint32_t scene = uid ? FilterScoutSceneDetail : FilterScoutSceneGuideReader;
    scene_manager_set_scene_state(app->scene_manager, scene, uid ? FilterScoutPageUid : 0);
    scene_manager_next_scene(app->scene_manager, scene);
    return true;
}

void filter_scout_scene_guide_on_exit(void* context) {
    UNUSED(context);
}
