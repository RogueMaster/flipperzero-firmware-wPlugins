#include "../filter_scout_i.h"

static void filter_scout_scene_detail_dump_version(FilterScoutApp* app) {
    const ScoutDump* dump = scout_engine_get_dump(app->engine);
    if(!dump->has_version) {
        furi_string_cat_str(
            app->text, "\n\nYour dump has no version, so it can't answer this check.");
    } else {
        furi_string_cat_printf(
            app->text,
            "\n\nYour dump answers %02X and its UID starts with %02X: %s.",
            dump->version_vendor,
            dump->uid0,
            scout_dump_version_ok(dump) ? "the reader accepts it" :
                                          "a reader with this check stops here");
    }
}

static void filter_scout_scene_detail_other(FilterScoutApp* app) {
    const ScoutRules* rules = &app->rules;
    furi_string_set_str(app->text, scout_kb_other_text);
    if(!rules->other_count) return;

    furi_string_cat_str(app->text, "\n");
    for(size_t i = 0; i < rules->other_count; i++) {
        const ScoutOther* other = &rules->other[i];
        const char* name = other->short_frame ? NULL : scout_rules_command_name(other->cmd);
        furi_string_cat_printf(
            app->text,
            "\n%02X%s%s  x%u",
            other->cmd,
            other->short_frame ? "(7)" : (name ? " " : ""),
            name ? name : "",
            other->count);
    }
    if(rules->other_dropped) {
        furi_string_cat_printf(app->text, "\n+%u more", rules->other_dropped);
    }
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
        furi_string_set_str(app->text, scout_kb_filters[page].text);
        if(with_scan && page == ScoutFilterVersion) filter_scout_scene_detail_dump_version(app);
    } else if(page == FilterScoutPageOther) {
        title = "Other commands";
        filter_scout_scene_detail_other(app);
    } else if(page == FilterScoutPageTags) {
        title = "Which tag?";
        furi_string_set_str(app->text, scout_kb_tags_text);
    } else {
        furi_string_printf(app->text, "Filter Scout %s\n\n%s", FAP_VERSION, scout_kb_about_text);
    }

    widget_reset(app->widget);
    widget_add_string_element(app->widget, 2, 11, AlignLeft, AlignBottom, FontPrimary, title);
    widget_add_rect_element(app->widget, 0, 13, 128, 1, 0, true);
    widget_add_text_scroll_element(app->widget, 0, 15, 128, 49, furi_string_get_cstr(app->text));
    view_dispatcher_switch_to_view(app->view_dispatcher, FilterScoutViewWidget);
}

bool filter_scout_scene_detail_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

void filter_scout_scene_detail_on_exit(void* context) {
    FilterScoutApp* app = context;
    widget_reset(app->widget);
}
