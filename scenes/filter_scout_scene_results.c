#include "../filter_scout_i.h"

static void filter_scout_scene_results_footer(FilterScoutApp* app, char* footer, size_t size) {
    const ScoutRules* rules = &app->rules;
    switch(scout_rules_verdict(rules)) {
    case ScoutVerdictNoReader:
        strlcpy(footer, "No reader seen", size);
        break;
    case ScoutVerdictAuthFailed:
        strlcpy(footer, "Dump password rejected", size);
        break;
    case ScoutVerdictDumpFailsVersion:
        strlcpy(footer, "Dump fails version check", size);
        break;
    case ScoutVerdictNoRead:
        strlcpy(footer, "Reader did not read it", size);
        break;
    case ScoutVerdictOk:
    default:
        if(app->dropped) {
            snprintf(footer, size, "Missed %lu frames", app->dropped);
        } else {
            snprintf(footer, size, "Polls: %u", rules->polls);
        }
        break;
    }
}

void filter_scout_scene_results_on_enter(void* context) {
    FilterScoutApp* app = context;
    const ScoutRules* rules = &app->rules;

    scout_menu_reset(app->menu, "Reader filters", "Tags");
    char value[12];
    for(size_t i = 0; i < ScoutFilterCount; i++) {
        if(rules->hits[i]) {
            snprintf(value, sizeof(value), "x%u", rules->hits[i]);
        } else {
            strlcpy(value, "no", sizeof(value));
        }
        scout_menu_add(
            app->menu,
            rules->hits[i] ? ScoutGlyphCheck : ScoutGlyphDash,
            scout_kb_filters[i].name,
            value);
    }
    if(rules->other_count) {
        snprintf(value, sizeof(value), "%u", rules->other_count + rules->other_dropped);
        scout_menu_add(app->menu, ScoutGlyphList, "Other commands", value);
    }

    char footer[28];
    filter_scout_scene_results_footer(app, footer, sizeof(footer));
    scout_menu_set_footer(app->menu, footer);
    scout_menu_set_selected(
        app->menu, scene_manager_get_scene_state(app->scene_manager, FilterScoutSceneResults));
    view_dispatcher_switch_to_view(app->view_dispatcher, FilterScoutViewMenu);
}

bool filter_scout_scene_results_on_event(void* context, SceneManagerEvent event) {
    FilterScoutApp* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;

    if(event.event == SCOUT_MENU_EVENT_TAB) {
        scene_manager_next_scene(app->scene_manager, FilterScoutSceneTags);
        return true;
    }

    // Rows: the filters in ScoutFilter order, then Other when present
    if(event.event > ScoutFilterCount) return false;
    scene_manager_set_scene_state(app->scene_manager, FilterScoutSceneResults, event.event);
    const uint32_t page = event.event < ScoutFilterCount ? event.event : FilterScoutPageOther;
    scene_manager_set_scene_state(
        app->scene_manager, FilterScoutSceneDetail, page | FILTER_SCOUT_PAGE_WITH_SCAN);
    scene_manager_next_scene(app->scene_manager, FilterScoutSceneDetail);
    return true;
}

void filter_scout_scene_results_on_exit(void* context) {
    UNUSED(context);
}
