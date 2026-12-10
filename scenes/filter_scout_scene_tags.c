#include "../filter_scout_i.h"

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
    case ScoutVerdictOk:
        break;
    }
    return false;
}

// "Checks: VER+OTP", and "+?" when the reader also sent commands the app does not know. No
// spaces: with them, all three and "?" need ~124 of 128 px and overflow the footer buffer
static void filter_scout_scene_tags_footer(
    const ScoutRules* rules,
    uint32_t found,
    char* footer,
    size_t size) {
    strlcpy(footer, "Checks: ", size);
    bool first = true;
    for(size_t i = 0; i < ScoutFilterCount; i++) {
        if(!(found & SCOUT_FILTER_BIT(i))) continue;
        if(!first) strlcat(footer, "+", size);
        strlcat(footer, scout_kb_filters[i].chip, size);
        first = false;
    }
    if(scout_rules_others(rules)) {
        strlcat(footer, first ? "?" : "+?", size);
    } else if(first) {
        strlcat(footer, "none", size);
    }
}

void filter_scout_scene_tags_on_enter(void* context) {
    FilterScoutApp* app = context;
    const ScoutRules* rules = &app->rules;
    const uint32_t found = scout_rules_found(rules);

    scout_menu_reset(app->menu, "Tags that fit", NULL);
    char blocker[SCOUT_MENU_EMPTY_MAX];
    if(filter_scout_scene_tags_blocker(rules, blocker, sizeof(blocker))) {
        scout_menu_set_empty(app->menu, blocker);
    } else {
        for(size_t i = 0; i < scout_kb_blanks_count; i++) {
            const ScoutBlank* blank = &scout_kb_blanks[i];
            if(scout_kb_blank_fits(blank, found)) {
                scout_menu_add(app->menu, ScoutGlyphTag, blank->name, blank->origin);
            }
        }
        char footer[SCOUT_MENU_FOOTER_MAX];
        filter_scout_scene_tags_footer(rules, found, footer, sizeof(footer));
        scout_menu_set_footer(app->menu, footer);
    }
    view_dispatcher_switch_to_view(app->view_dispatcher, FilterScoutViewMenu);
}

bool filter_scout_scene_tags_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    // OK on a tag does nothing: the row is the whole answer
    return event.type == SceneManagerEventTypeCustom;
}

void filter_scout_scene_tags_on_exit(void* context) {
    UNUSED(context);
}
