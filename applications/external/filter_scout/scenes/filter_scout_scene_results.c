#include "../filter_scout_i.h"

// For a reader stopped at the UID its page, then the reader's filter rows, then Other: OK on a
// row sends its index
_Static_assert(ScoutFilterCount + 2 <= SCOUT_MENU_ROWS_MAX, "every result row fits the menu");

static void filter_scout_scene_results_footer(
    const ScoutRules* rules,
    ScoutVerdict verdict,
    char* footer,
    size_t size) {
    switch(verdict) {
    case ScoutVerdictNoReader:
        strlcpy(footer, "No reader seen", size);
        return;
    case ScoutVerdictAuthFailed:
        strlcpy(footer, "Dump password rejected", size);
        return;
    case ScoutVerdictDumpFailsVersion:
        strlcpy(footer, "Dump fails version check", size);
        return;
    case ScoutVerdictIncomplete:
        strlcpy(footer, "Reader did not finish", size);
        return;
    case ScoutVerdictStoppedAtUid:
        strlcpy(footer, "Reader stopped at the UID", size);
        return;
    case ScoutVerdictMissedFrames:
        break;
    case ScoutVerdictOk:
        // Frames lost after every filter was seen change nothing, but are still worth saying
        if(!rules->dropped) {
            snprintf(footer, size, "Polls: %u (%u full)", rules->polls, rules->checks);
            return;
        }
        break;
    }
    snprintf(footer, size, "Missed %lu frames", rules->dropped);
}

void filter_scout_scene_results_on_enter(void* context) {
    FilterScoutApp* app = context;
    const ScoutRules* rules = &app->rules;
    const ScoutVerdict verdict = scout_rules_verdict(rules);
    // Only a conclusive scan says "no"; otherwise a command not seen may just not have come yet
    const bool conclusive = scout_rules_conclusive(rules);
    const uint32_t watched = scout_rules_watched(rules);
    const uint32_t filters = scout_rules_reader_filters(rules->reader);

    scout_menu_reset(app->menu, "Results", "Again", "Tags");
    // Only the door tells whether the UID was enough
    if(verdict == ScoutVerdictStoppedAtUid)
        scout_menu_add(app->menu, ScoutGlyphInfo, "Door opened?", "");
    char value[SCOUT_MENU_VALUE_MAX];
    for(size_t i = 0; i < ScoutFilterCount; i++) {
        if(!(filters & SCOUT_FILTER_BIT(i))) continue;
        if(rules->hits[i]) {
            snprintf(value, sizeof(value), "x%u", rules->hits[i]);
        } else {
            const bool no = conclusive && (watched & SCOUT_FILTER_BIT(i));
            strlcpy(value, no ? "no" : "?", sizeof(value));
        }
        scout_menu_add(
            app->menu,
            rules->hits[i] ? ScoutGlyphCheck : ScoutGlyphDash,
            scout_kb_filters[i].name,
            value);
    }
    // Shown at 0 too: it says the app watched for filters it does not know, and saw none
    const uint32_t others = scout_rules_others(rules);
    if(others || conclusive) {
        snprintf(value, sizeof(value), "%lu", others);
    } else {
        strlcpy(value, "?", sizeof(value));
    }
    scout_menu_add(app->menu, others ? ScoutGlyphList : ScoutGlyphDash, "Other commands", value);

    char footer[SCOUT_MENU_FOOTER_MAX];
    filter_scout_scene_results_footer(rules, verdict, footer, sizeof(footer));
    scout_menu_set_footer(app->menu, footer);
    scout_menu_set_selected(
        app->menu, scene_manager_get_scene_state(app->scene_manager, FilterScoutSceneResults));
    view_dispatcher_switch_to_view(app->view_dispatcher, FilterScoutViewMenu);
}

bool filter_scout_scene_results_on_event(void* context, SceneManagerEvent event) {
    FilterScoutApp* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;

    // Back from Tags or Detail returns to the row that was highlighted
    scene_manager_set_scene_state(
        app->scene_manager, FilterScoutSceneResults, scout_menu_get_selected(app->menu));

    if(event.event == SCOUT_MENU_EVENT_TAB) {
        scene_manager_set_scene_state(app->scene_manager, FilterScoutSceneTags, 0);
        scene_manager_next_scene(app->scene_manager, FilterScoutSceneTags);
        return true;
    }
    if(event.event == SCOUT_MENU_EVENT_LEFT_TAB) {
        // Scan takes Results' place on the stack, as before: Back still leads home
        if(filter_scout_scan_start(app, NULL)) {
            scene_manager_search_and_switch_to_another_scene(
                app->scene_manager, FilterScoutSceneScan);
        }
        return true;
    }

    // "Door opened?" comes first, if shown
    const bool stopped = scout_rules_verdict(&app->rules) == ScoutVerdictStoppedAtUid;
    uint32_t page;
    if(stopped && event.event == 0) {
        page = FilterScoutPageUid;
    } else if(!filter_scout_row_page(
                  scout_rules_reader_filters(app->rules.reader),
                  event.event - stopped,
                  FilterScoutPageOther,
                  &page)) {
        return false;
    }
    scene_manager_set_scene_state(
        app->scene_manager, FilterScoutSceneDetail, page | FILTER_SCOUT_PAGE_WITH_SCAN);
    scene_manager_next_scene(app->scene_manager, FilterScoutSceneDetail);
    return true;
}

void filter_scout_scene_results_on_exit(void* context) {
    UNUSED(context);
}
