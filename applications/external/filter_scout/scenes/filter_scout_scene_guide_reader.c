#include "../filter_scout_i.h"

// The Guide scene's state is the reader
static ScoutReader filter_scout_scene_guide_reader_get(FilterScoutApp* app) {
    return scene_manager_get_scene_state(app->scene_manager, FilterScoutSceneGuide);
}

// Rows: the reader's filters in ScoutFilter order, then the "Which tag?" page
void filter_scout_scene_guide_reader_on_enter(void* context) {
    FilterScoutApp* app = context;
    const ScoutReader reader = filter_scout_scene_guide_reader_get(app);
    const uint32_t filters = scout_rules_reader_filters(reader);

    scout_menu_reset(app->menu, scout_kb_readers[reader].name, NULL, NULL);
    for(size_t i = 0; i < ScoutFilterCount; i++) {
        if(filters & SCOUT_FILTER_BIT(i)) {
            scout_menu_add(app->menu, ScoutGlyphInfo, scout_kb_filters[i].name, "");
        }
    }
    scout_menu_add(app->menu, ScoutGlyphTag, "Which tag?", "");
    scout_menu_set_selected(
        app->menu, scene_manager_get_scene_state(app->scene_manager, FilterScoutSceneGuideReader));
    view_dispatcher_switch_to_view(app->view_dispatcher, FilterScoutViewMenu);
}

bool filter_scout_scene_guide_reader_on_event(void* context, SceneManagerEvent event) {
    FilterScoutApp* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;

    const ScoutReader reader = filter_scout_scene_guide_reader_get(app);
    uint32_t page;
    if(!filter_scout_row_page(
           scout_rules_reader_filters(reader), event.event, FilterScoutPageTags + reader, &page)) {
        return false;
    }

    scene_manager_set_scene_state(app->scene_manager, FilterScoutSceneGuideReader, event.event);
    scene_manager_set_scene_state(app->scene_manager, FilterScoutSceneDetail, page);
    scene_manager_next_scene(app->scene_manager, FilterScoutSceneDetail);
    return true;
}

void filter_scout_scene_guide_reader_on_exit(void* context) {
    UNUSED(context);
}
