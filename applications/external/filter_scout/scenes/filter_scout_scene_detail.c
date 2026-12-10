#include "../filter_scout_i.h"

#define FILTER_SCOUT_INCOMPLETE "but the scan was incomplete"

// From the results, what this scan found comes first and the article follows it
static void filter_scout_scene_detail_filter_scan(FilterScoutApp* app, ScoutFilter filter) {
    const ScoutRules* rules = &app->rules;
    if(rules->hits[filter]) {
        furi_string_printf(
            app->text, "This reader: x%u in %u polls.\n", rules->hits[filter], rules->polls);
    } else if(!(scout_rules_watched(rules) & SCOUT_FILTER_BIT(filter))) {
        furi_string_set_str(
            app->text, "This reader: unknown. Your firmware can't see this check: update it.\n");
    } else if(scout_rules_verdict(rules) == ScoutVerdictOk) {
        furi_string_printf(app->text, "This reader: not seen in %u polls.\n", rules->polls);
    } else {
        furi_string_set_str(app->text, "This reader: not seen, " FILTER_SCOUT_INCOMPLETE ".\n");
    }

    if(filter == ScoutFilterVersion) {
        const ScoutDump* dump = scout_engine_get_dump(app->engine);
        if(!dump->has_version) {
            furi_string_cat_str(app->text, "Your dump: no version, so it fails.\n");
        } else {
            furi_string_cat_printf(
                app->text,
                "Your dump: answers %02X, UID starts with %02X, so it %s.\n",
                dump->version_vendor,
                dump->uid0,
                scout_dump_version_ok(dump) ? "passes" : "fails");
        }
    }
    furi_string_cat_printf(app->text, "\n%s", scout_kb_filters[filter].text);
}

static void filter_scout_scene_detail_other(FilterScoutApp* app) {
    const ScoutRules* rules = &app->rules;
    furi_string_reset(app->text);
    if(!rules->other_count) {
        const bool conclusive = scout_rules_verdict(rules) == ScoutVerdictOk;
        furi_string_set_str(
            app->text,
            conclusive ? "None seen in this scan.\n" :
                         "None seen, " FILTER_SCOUT_INCOMPLETE ".\n");
    }
    for(size_t i = 0; i < rules->other_count; i++) {
        const ScoutOther* other = &rules->other[i];
        const char* name = other->short_frame ? NULL : scout_rules_command_name(other->cmd);
        furi_string_cat_printf(
            app->text,
            "%02X%s%s  x%u\n",
            other->cmd,
            other->short_frame ? "(7)" : (name ? " " : ""),
            name ? name : "",
            other->count);
    }
    if(rules->other_dropped) {
        furi_string_cat_printf(app->text, "+%u more\n", rules->other_dropped);
    }
    if(rules->garbled) {
        furi_string_cat_printf(app->text, "Broken frames: %u\n", rules->garbled);
    }
    furi_string_cat_printf(app->text, "\n%s", scout_kb_other_text);
}

void filter_scout_scene_detail_on_enter(void* context) {
    FilterScoutApp* app = context;
    const uint32_t state =
        scene_manager_get_scene_state(app->scene_manager, FilterScoutSceneDetail);
    const uint32_t page = state & ~FILTER_SCOUT_PAGE_WITH_SCAN;
    const bool with_scan = state & FILTER_SCOUT_PAGE_WITH_SCAN;

    const char* title = "About";
    if(page < ScoutFilterCount) {
        title = scout_kb_filters[page].name;
        if(with_scan) {
            filter_scout_scene_detail_filter_scan(app, page);
        } else {
            furi_string_set_str(app->text, scout_kb_filters[page].text);
        }
    } else if(page == FilterScoutPageOther) {
        title = "Other commands";
        filter_scout_scene_detail_other(app);
    } else if(page == FilterScoutPageTags) {
        title = "Which tag?";
        furi_string_set_str(app->text, scout_kb_tags_text);
    } else {
        furi_check(page == FilterScoutPageAbout);
        furi_string_printf(app->text, "Filter Scout %s\n\n%s", FAP_VERSION, scout_kb_about_text);
    }

    scout_text_set(app->text_view, title, furi_string_get_cstr(app->text));
    view_dispatcher_switch_to_view(app->view_dispatcher, FilterScoutViewText);
}

bool filter_scout_scene_detail_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

void filter_scout_scene_detail_on_exit(void* context) {
    UNUSED(context);
}
