#include "../filter_scout_i.h"

#define FILTER_SCOUT_INCOMPLETE "but the scan was incomplete"

// From the results, what this scan found comes first and the article follows it
static void filter_scout_scene_detail_filter_scan(FilterScoutApp* app, ScoutFilter filter) {
    const ScoutRules* rules = &app->rules;
    if(rules->hits[filter]) {
        furi_string_printf(
            app->text, "This reader: x%u in %u polls.\n", rules->hits[filter], rules->polls);
    } else if(scout_rules_unseeable(rules) & SCOUT_FILTER_BIT(filter)) {
        furi_string_set_str(
            app->text, "This reader: unknown. Your firmware can't see this check: update it.\n");
    } else if(!(scout_rules_watched(rules) & SCOUT_FILTER_BIT(filter))) {
        furi_string_set_str(
            app->text,
            "This reader: unknown. The frame that settles it was not seen: scan again.\n");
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
        const char* name =
            other->short_frame ? NULL : scout_rules_command_name(rules->reader, other->cmd);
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

// "\nPasses: EMU, Gen1": chip names keep it to one line. Nothing when there are none
static void
    filter_scout_scene_detail_names(FuriString* text, const char* label, uint32_t filters) {
    if(!filters) return;
    furi_string_cat_str(text, label);
    const char* separator = "";
    for(size_t i = 0; i < ScoutFilterCount; i++) {
        if(!(filters & SCOUT_FILTER_BIT(i))) continue;
        furi_string_cat_printf(text, "%s%s", separator, scout_kb_filters[i].chip);
        separator = ", ";
    }
}

// A tag's page: its full name, what its "*" means, then the filters of its reader family it
// passes and fails. The "*" is why the page was opened, so its reason comes before the fold
static void filter_scout_scene_detail_blank(FilterScoutApp* app, const ScoutBlank* blank) {
    const char* bracket = blank->alias ? blank->alias : blank->origin;
    furi_string_set_str(app->text, blank->name);
    if(bracket[0]) furi_string_cat_printf(app->text, " (%s)", bracket);
    if(blank->unsure) {
        furi_string_cat_printf(app->text, "*\n* %s", scout_kb_readers[blank->reader].unsure_text);
    }
    const uint32_t filters = scout_rules_reader_filters(blank->reader);
    filter_scout_scene_detail_names(app->text, "\nPasses: ", filters & blank->passes);
    const uint32_t fails = filters & ~blank->passes;
    filter_scout_scene_detail_names(app->text, "\nFails: ", fails);
    // Tags lists a tag only when the scan saw the reader skip every filter it fails
    if(fails) furi_string_cat_str(app->text, " (not run here)");
}

void filter_scout_scene_detail_on_enter(void* context) {
    FilterScoutApp* app = context;
    const uint32_t state =
        scene_manager_get_scene_state(app->scene_manager, FilterScoutSceneDetail);
    const uint32_t page = state & ~FILTER_SCOUT_PAGE_WITH_SCAN;
    const bool with_scan = state & FILTER_SCOUT_PAGE_WITH_SCAN;

    const char* title = "About";
    if(state & FILTER_SCOUT_PAGE_BLANK) {
        const size_t index = state & ~FILTER_SCOUT_PAGE_BLANK;
        furi_check(index < scout_kb_blanks_count);
        title = scout_kb_blanks[index].name;
        filter_scout_scene_detail_blank(app, &scout_kb_blanks[index]);
    } else if(page < ScoutFilterCount) {
        title = scout_kb_filters[page].name;
        if(with_scan) {
            filter_scout_scene_detail_filter_scan(app, page);
        } else {
            furi_string_set_str(app->text, scout_kb_filters[page].text);
        }
    } else if(page == FilterScoutPageOther) {
        title = "Other commands";
        filter_scout_scene_detail_other(app);
    } else if(page < FilterScoutPageAbout) {
        title = "Which tag?";
        furi_string_set_str(app->text, scout_kb_readers[page - FilterScoutPageTags].tags_text);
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
