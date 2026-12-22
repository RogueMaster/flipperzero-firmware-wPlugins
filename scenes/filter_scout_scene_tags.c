#include "../filter_scout_i.h"

_Static_assert(SCOUT_KB_TAGS_MAX <= SCOUT_MENU_ROWS_MAX, "every tag of a reader gets a row");

// Why there is no advice: "nothing found" only means "no filter" when the scan was conclusive.
// @return false when there is advice
static bool filter_scout_scene_tags_blocker(const ScoutRules* rules, char* text, size_t size) {
    switch(scout_rules_verdict(rules)) {
    case ScoutVerdictNoReader:
        strlcpy(text, "No reader seen.\nHold the Flipper to the\nreader and scan again.", size);
        return true;
    case ScoutVerdictAuthFailed:
        strlcpy(text, "The reader rejected\nthe dump's password.\nCheck the dump.", size);
        return true;
    case ScoutVerdictDumpFailsVersion:
        strlcpy(text, "Your dump fails the\nversion check. Fix the\ndump and scan again.", size);
        return true;
    case ScoutVerdictIncomplete:
        strlcpy(text, "The reader did not\nfinish with the tag.\nHold still, scan again.", size);
        return true;
    case ScoutVerdictMissedFrames:
        snprintf(text, size, "Missed %lu frames.\nScan again for advice.", rules->dropped);
        return true;
    case ScoutVerdictStoppedAtUid:
    case ScoutVerdictOk:
        break;
    }
    return false;
}

// "Gen1 OTP1 OTP2? MF3 ?": the checks counted, "?" after one the reader may have run unseen, a
// lone "?" for commands the app does not know, which Results lists too. Iron Logic's four, all
// marked, and the lone "?" take 121 of 128 px. TP rules out no tag, so it shows only once seen,
// and then the other four are off
static void filter_scout_scene_tags_footer(
    const ScoutRules* rules,
    uint32_t checks,
    char* footer,
    size_t size) {
    // No filter is known: if the UID isn't enough, the reader may run any on a tag it wants
    if(scout_rules_verdict(rules) == ScoutVerdictStoppedAtUid) {
        strlcpy(footer, "Only if the UID is enough", size);
        return;
    }
    const uint32_t found = scout_rules_found(rules);
    const uint32_t shown = checks & ~(SCOUT_FILTERS_DATA & ~found);
    footer[0] = '\0';
    scout_kb_chips_cat(footer, size, shown, shown & ~found);
    if(scout_rules_others(rules)) {
        strlcat(footer, footer[0] ? " ?" : "?", size);
    } else if(!footer[0]) {
        strlcpy(footer, "No checks", size);
    }
}

void filter_scout_scene_tags_on_enter(void* context) {
    FilterScoutApp* app = context;
    const ScoutRules* rules = &app->rules;
    // A check the reader may have run unseen counts: a blank that fails it may be rejected
    const uint32_t checks = scout_rules_may_check(rules);

    scout_menu_reset(app->menu, "Tags that fit", NULL, NULL);
    char blocker[SCOUT_MENU_EMPTY_MAX];
    if(filter_scout_scene_tags_blocker(rules, blocker, sizeof(blocker))) {
        scout_menu_set_empty(app->menu, blocker);
    } else {
        // The same lookup as OK on a row, so a row always opens its own tag
        for(size_t row = 0;; row++) {
            const size_t index = scout_kb_nth_fitting(rules->reader, checks, row);
            if(index >= scout_kb_blanks_count) break;
            const ScoutBlank* blank = &scout_kb_blanks[index];
            char label[SCOUT_MENU_LABEL_MAX];
            snprintf(label, sizeof(label), "%s%s", blank->name, blank->unsure ? "*" : "");
            scout_menu_add(app->menu, ScoutGlyphTag, label, blank->origin);
        }
        // Back from a tag's page: rows are fixed for a scan, so the saved row is still that tag
        scout_menu_set_selected(
            app->menu, scene_manager_get_scene_state(app->scene_manager, FilterScoutSceneTags));
        char footer[SCOUT_MENU_FOOTER_MAX];
        filter_scout_scene_tags_footer(rules, checks, footer, sizeof(footer));
        scout_menu_set_footer(app->menu, footer);
    }
    view_dispatcher_switch_to_view(app->view_dispatcher, FilterScoutViewMenu);
}

bool filter_scout_scene_tags_on_event(void* context, SceneManagerEvent event) {
    FilterScoutApp* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;
    // Not a row: a stray event, like a second OK from the scan
    if(event.event >= SCOUT_MENU_ROWS_MAX) return true;
    const size_t index =
        scout_kb_nth_fitting(app->rules.reader, scout_rules_may_check(&app->rules), event.event);
    // The rows came from this lookup
    furi_check(index < scout_kb_blanks_count);

    // Back from the page lands on this row
    scene_manager_set_scene_state(app->scene_manager, FilterScoutSceneTags, event.event);
    scene_manager_set_scene_state(
        app->scene_manager, FilterScoutSceneDetail, FILTER_SCOUT_PAGE_BLANK | index);
    scene_manager_next_scene(app->scene_manager, FilterScoutSceneDetail);
    return true;
}

void filter_scout_scene_tags_on_exit(void* context) {
    UNUSED(context);
}
