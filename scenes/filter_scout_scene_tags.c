#include "../filter_scout_i.h"

// Why there is no advice: "nothing found" only means "no filter" when the reader got through
static const char* filter_scout_scene_tags_blocker(ScoutVerdict verdict) {
    switch(verdict) {
    case ScoutVerdictNoReader:
        return "No reader seen.\nHold the Flipper to the\nreader and scan again.";
    case ScoutVerdictAuthFailed:
        return "The reader rejected\nthe dump's password.\nCheck the dump.";
    case ScoutVerdictDumpFailsVersion:
        return "Your dump fails the\nversion check, so the\nreader stopped there.";
    case ScoutVerdictNoRead:
        return "The reader did not\nread the tag.\nScan again.";
    case ScoutVerdictOk:
    default:
        return NULL;
    }
}

static void filter_scout_scene_tags_footer(uint32_t found, char* footer, size_t size) {
    strlcpy(footer, "Checks: ", size);
    if(!found) {
        strlcat(footer, "none", size);
        return;
    }
    bool first = true;
    for(size_t i = 0; i < ScoutFilterCount; i++) {
        if(!(found & SCOUT_FILTER_BIT(i))) continue;
        if(!first) strlcat(footer, " + ", size);
        strlcat(footer, scout_kb_filters[i].chip, size);
        first = false;
    }
}

void filter_scout_scene_tags_on_enter(void* context) {
    FilterScoutApp* app = context;
    const uint32_t found = scout_rules_found(&app->rules);

    scout_menu_reset(app->menu, "Tags that fit", NULL);
    char text[72];
    const char* blocker = filter_scout_scene_tags_blocker(scout_rules_verdict(&app->rules));
    if(blocker) {
        scout_menu_set_empty(app->menu, blocker);
    } else if(app->dropped && found != SCOUT_FILTERS_ALL) {
        // A lost frame may have been the probe of a filter not shown
        snprintf(text, sizeof(text), "Missed %lu frames.\nScan again for advice.", app->dropped);
        scout_menu_set_empty(app->menu, text);
    } else {
        for(size_t i = 0; i < scout_kb_blanks_count; i++) {
            const ScoutBlank* blank = &scout_kb_blanks[i];
            if(scout_kb_blank_fits(blank, found)) {
                scout_menu_add(app->menu, ScoutGlyphTag, blank->name, blank->origin);
            }
        }
        filter_scout_scene_tags_footer(found, text, sizeof(text));
        scout_menu_set_footer(app->menu, text);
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
