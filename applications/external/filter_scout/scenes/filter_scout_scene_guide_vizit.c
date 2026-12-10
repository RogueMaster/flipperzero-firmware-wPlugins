#include "../filter_scout_i.h"

// Rows: the filters in ScoutFilter order, then the tags page
void filter_scout_scene_guide_vizit_on_enter(void* context) {
    FilterScoutApp* app = context;
    scout_menu_reset(app->menu, "Vizit", NULL);
    for(size_t i = 0; i < ScoutFilterCount; i++) {
        scout_menu_add(app->menu, ScoutGlyphInfo, scout_kb_filters[i].name, "");
    }
    scout_menu_add(app->menu, ScoutGlyphTag, "Which tag?", "");
    scout_menu_set_selected(
        app->menu, scene_manager_get_scene_state(app->scene_manager, FilterScoutSceneGuideVizit));
    view_dispatcher_switch_to_view(app->view_dispatcher, FilterScoutViewMenu);
}

bool filter_scout_scene_guide_vizit_on_event(void* context, SceneManagerEvent event) {
    FilterScoutApp* app = context;
    if(event.type != SceneManagerEventTypeCustom || event.event > ScoutFilterCount) return false;

    scene_manager_set_scene_state(app->scene_manager, FilterScoutSceneGuideVizit, event.event);
    const uint32_t page = event.event < ScoutFilterCount ? event.event : FilterScoutPageTags;
    scene_manager_set_scene_state(app->scene_manager, FilterScoutSceneDetail, page);
    scene_manager_next_scene(app->scene_manager, FilterScoutSceneDetail);
    return true;
}

void filter_scout_scene_guide_vizit_on_exit(void* context) {
    UNUSED(context);
}
