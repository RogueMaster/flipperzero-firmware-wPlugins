#include "../filter_scout_i.h"

// A reader silent this long is shown as QUIET
#define FILTER_SCOUT_TALKING_MS (1000U)

static void filter_scout_scene_scan_refresh(FilterScoutApp* app) {
    const ScoutRules* rules = &app->rules;
    const uint32_t now = furi_get_tick();

    ScoutScanModel model = {0};
    strlcpy(model.tag, scout_engine_get_dump(app->engine)->name, sizeof(model.tag));
    if(!rules->frames) {
        model.state = ScoutScanStateWaiting;
    } else if(now - app->last_frame_tick < furi_ms_to_ticks(FILTER_SCOUT_TALKING_MS)) {
        model.state = ScoutScanStateTalking;
    } else {
        model.state = ScoutScanStateQuiet;
    }
    model.polls = rules->polls;
    model.frames = rules->frames;
    model.dropped = scout_engine_get_dropped(app->engine);
    memcpy(model.hits, rules->hits, sizeof(model.hits));
    model.phase = app->phase;
    scout_scan_update(app->scan, &model);
}

static void filter_scout_scene_scan_tick(FilterScoutApp* app) {
    uint32_t new_hits = 0;
    if(scout_engine_drain(app->engine, &app->rules, &new_hits)) {
        app->last_frame_tick = furi_get_tick();
    }
    if(new_hits) notification_message(app->notifications, &sequence_single_vibro);
    app->phase++;
    filter_scout_scene_scan_refresh(app);
}

static void filter_scout_scene_scan_finish(FilterScoutApp* app) {
    scout_engine_stop(app->engine);
    // Frames queued before the stop still count
    uint32_t new_hits = 0;
    scout_engine_drain(app->engine, &app->rules, &new_hits);
    app->dropped = scout_engine_get_dropped(app->engine);

    // Always the results, so a scan nothing polled says "No reader seen" instead of vanishing.
    // Back from them goes home, not into another file pick
    scene_manager_set_scene_state(app->scene_manager, FilterScoutSceneResults, 0);
    scene_manager_search_and_switch_to_another_scene(app->scene_manager, FilterScoutSceneResults);
}

void filter_scout_scene_scan_on_enter(void* context) {
    FilterScoutApp* app = context;
    app->last_frame_tick = 0;
    app->phase = 0;
    filter_scout_scene_scan_refresh(app);
    notification_message(app->notifications, &sequence_blink_start_cyan);
    view_dispatcher_switch_to_view(app->view_dispatcher, FilterScoutViewScan);
}

bool filter_scout_scene_scan_on_event(void* context, SceneManagerEvent event) {
    FilterScoutApp* app = context;
    if(event.type == SceneManagerEventTypeTick) {
        filter_scout_scene_scan_tick(app);
        return true;
    }
    if(event.type == SceneManagerEventTypeBack ||
       (event.type == SceneManagerEventTypeCustom && event.event == SCOUT_SCAN_EVENT_DONE)) {
        filter_scout_scene_scan_finish(app);
        return true;
    }
    return false;
}

void filter_scout_scene_scan_on_exit(void* context) {
    FilterScoutApp* app = context;
    // Also covers leaving by any other path: stopping twice is fine
    scout_engine_stop(app->engine);
    notification_message(app->notifications, &sequence_blink_stop);
}
