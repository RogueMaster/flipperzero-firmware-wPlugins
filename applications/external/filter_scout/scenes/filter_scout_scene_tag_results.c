#include "../filter_scout_i.h"

// Test tag's results: a row per filter of the reader picked, then the tags that behave the same
// way, then Test again

static void filter_scout_scene_tag_results_value(
    const ScoutTagTest* test,
    ScoutFilter filter,
    const ScoutTagScore* score,
    char* value,
    size_t size) {
    // Format wide, then cut: -Wformat-truncation sizes %ld by its type, though every value fits
    char text[32];
    if(score->outcome == ScoutTagUnknown) {
        strlcpy(text, "?", sizeof(text));
    } else if(filter == ScoutFilterIlOtp2) {
        // The slot, which says how close it came; an early nT counts, not the usual one
        const int32_t slot = scout_tag_slot(&test->nt);
        if(test->nt.early) {
            strlcpy(text, "<+1 caught", sizeof(text));
        } else {
            snprintf(
                text,
                sizeof(text),
                "%+ld%s %s",
                (long)slot,
                scout_tag_sweep_open(&test->nt) ? "+" : "",
                score->outcome == ScoutTagPass ? "passes" : "caught");
        }
    } else if(score->outcome == ScoutTagPass) {
        strlcpy(text, "passes", sizeof(text));
    } else if(score->outcome == ScoutTagCaught) {
        strlcpy(text, "caught", sizeof(text));
    } else {
        // The row's cross says caught: "caught 2/3" would run into Vizit's longer names
        snprintf(text, sizeof(text), "%u/%u", score->n - score->k, score->n);
    }
    strlcpy(value, text, size);
}

static ScoutGlyph filter_scout_scene_tag_results_glyph(const ScoutTagScore* score) {
    switch(score->outcome) {
    case ScoutTagPass:
        return ScoutGlyphCheck;
    case ScoutTagCaught:
    case ScoutTagMixed:
        return ScoutGlyphCross;
    default:
        return ScoutGlyphUnknown;
    }
}

// "Caught: Gen1 OTP2", or how many it passed. caught: in any run. A page 3 not restored comes
// first: the tag needs it back. Caught by all is a count, as passing all is
static void filter_scout_scene_tag_results_footer(
    const ScoutTagTest* test,
    uint32_t filters,
    uint32_t passed,
    uint32_t caught,
    char* out,
    size_t size) {
    if(scout_tag_unrestored(test)) {
        strlcpy(out, FILTER_SCOUT_UNRESTORED, size);
        return;
    }
    const int32_t total = __builtin_popcount(filters);
    if(caught == filters) {
        snprintf(out, size, "Caught by all %ld", (long)total);
    } else if(caught) {
        strlcpy(out, "Caught: ", size);
        scout_kb_chips_cat(out, size, caught, 0);
    } else if(__builtin_popcount(passed) == total) {
        snprintf(out, size, "Passes all %ld", (long)total);
    } else {
        const int32_t pass = __builtin_popcount(passed);
        snprintf(out, size, "Passes %ld, %ld unknown", (long)pass, (long)(total - pass));
    }
}

void filter_scout_scene_tag_results_on_enter(void* context) {
    FilterScoutApp* app = context;
    const ScoutTagTest* test = &app->tag;
    char title[SCOUT_TAG_UID_TEXT_MAX];
    scout_tag_uid_format(&test->card, title, sizeof(title));
    scout_menu_reset(app->menu, title, NULL);

    char value[SCOUT_MENU_VALUE_MAX];
    const uint32_t filters = scout_tag_filters(test);
    uint32_t stopped = 0;
    for(size_t i = 0; i < ScoutFilterCount; i++) {
        if(!(filters & SCOUT_FILTER_BIT(i))) continue;
        const ScoutTagScore score = scout_tag_score(test, i);
        if(score.outcome == ScoutTagCaught || score.outcome == ScoutTagMixed) {
            stopped |= SCOUT_FILTER_BIT(i);
        }
        filter_scout_scene_tag_results_value(test, i, &score, value, sizeof(value));
        scout_menu_add(
            app->menu,
            filter_scout_scene_tag_results_glyph(&score),
            scout_kb_filters[i].name,
            value);
    }
    // With nothing settled every tag matches: say so instead of a count
    uint32_t passed = 0;
    uint32_t caught = 0;
    scout_tag_split(test, &passed, &caught);
    if(passed | caught) {
        snprintf(
            value, sizeof(value), "%u", scout_kb_count_behaving(test->reader, passed, caught));
    } else {
        strlcpy(value, "?", sizeof(value));
    }
    scout_menu_add(app->menu, ScoutGlyphTag, "Looks like", value);
    // Last, so one Up from the first row reaches it
    scout_menu_add(app->menu, ScoutGlyphAgain, "Test again", "");

    char footer[SCOUT_MENU_FOOTER_MAX];
    filter_scout_scene_tag_results_footer(test, filters, passed, stopped, footer, sizeof(footer));
    scout_menu_set_footer(app->menu, footer);
    scout_menu_set_selected(
        app->menu, scene_manager_get_scene_state(app->scene_manager, FilterScoutSceneTagResults));
    view_dispatcher_switch_to_view(app->view_dispatcher, FilterScoutViewMenu);
}

bool filter_scout_scene_tag_results_on_event(void* context, SceneManagerEvent event) {
    FilterScoutApp* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;

    // Back from Detail returns to the row that was highlighted
    scene_manager_set_scene_state(
        app->scene_manager, FilterScoutSceneTagResults, scout_menu_get_selected(app->menu));

    const uint32_t filters = scout_tag_filters(&app->tag);
    if(filter_scout_row_is_again(filters, event.event)) {
        // The test takes the results' place on the stack: Back still leads home
        scene_manager_search_and_switch_to_another_scene(
            app->scene_manager, FilterScoutSceneTagTest);
        return true;
    }

    uint32_t page;
    if(!filter_scout_row_page(filters, event.event, FilterScoutPageOther, &page)) {
        return false;
    }
    scene_manager_set_scene_state(
        app->scene_manager, FilterScoutSceneDetail, page | FILTER_SCOUT_PAGE_TAG);
    scene_manager_next_scene(app->scene_manager, FilterScoutSceneDetail);
    return true;
}

void filter_scout_scene_tag_results_on_exit(void* context) {
    UNUSED(context);
}
