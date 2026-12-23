#include "../filter_scout_i.h"

// A reader that sent no command this long is QUIET. Polling a sleeping tag doesn't count: a
// reader does it for as long as the tag lies there
#define FILTER_SCOUT_TALKING_MS (1000U)
// OK this soon is the second press of a double one on the row that started the scan
#define FILTER_SCOUT_OK_DEAF_MS (500U)

static bool filter_scout_scene_scan_passed(uint32_t since, uint32_t ms) {
    return furi_get_tick() - since >= furi_ms_to_ticks(ms);
}

static bool filter_scout_scene_scan_quiet(const FilterScoutApp* app) {
    return filter_scout_scene_scan_passed(app->last_command_tick, FILTER_SCOUT_TALKING_MS);
}

static void filter_scout_scene_scan_refresh(FilterScoutApp* app) {
    const ScoutRules* rules = &app->rules;

    ScoutScanStatus status = {
        .state = ScoutScanStateQuiet,
        .polls = rules->polls,
        .frames = rules->frames,
        .dropped = rules->dropped,
        .watched = scout_rules_watched(rules),
        // A reader that asks for more does so within a second, most times
        .hold = scout_rules_only_uid(rules) &&
                filter_scout_scene_scan_passed(app->first_poll_tick, FILTER_SCOUT_TALKING_MS),
    };
    if(app->scan_done) {
        status.state = ScoutScanStateDone;
    } else if(!rules->commands) {
        status.state = ScoutScanStateWaiting;
    } else if(!filter_scout_scene_scan_quiet(app)) {
        status.state = ScoutScanStateTalking;
    }
    memcpy(status.hits, rules->hits, sizeof(status.hits));
    scout_scan_update(app->scan, &status, app->phase);
}

// Frames queued before the stop still count
static void filter_scout_scene_scan_stop(FilterScoutApp* app) {
    scout_engine_stop(app->engine);
    uint32_t new_hits = 0;
    scout_engine_drain(app->engine, &app->rules, &new_hits);
}

// Stop emulating but stay here: the final chips wait for OK
static void filter_scout_scene_scan_done(FilterScoutApp* app) {
    filter_scout_scene_scan_stop(app);
    app->scan_done = true;
    notification_message(app->notifications, &sequence_blink_stop);
    notification_message(app->notifications, &sequence_double_vibro);
    // TP's guard kept the reader from writing, so the scan left the tag it copies as it was.
    // Scan reader's dump has none of the reader's keys: it never could write, so no note
    if(scout_rules_tp_guarded(&app->rules) && filter_scout_scan_own_dump(app)) {
        scout_scan_show_tp_note(app->scan, app->rules.tp.state == ScoutTpSeen);
    }
}

static void filter_scout_scene_scan_tick(FilterScoutApp* app) {
    // Nothing changes once emulation stopped
    if(app->scan_done) return;

    const uint32_t commands = app->rules.commands;
    const bool polled = app->rules.polls;
    uint32_t new_hits = 0;
    scout_engine_drain(app->engine, &app->rules, &new_hits);
    if(app->rules.commands != commands) app->last_command_tick = furi_get_tick();
    if(!polled) app->first_poll_tick = furi_get_tick();
    if(new_hits) notification_message(app->notifications, &sequence_single_vibro);
    if(filter_scout_scene_scan_passed(app->first_poll_tick, SCOUT_UID_WAIT_MS)) {
        scout_rules_uid_wait_over(&app->rules);
    }

    if(scout_rules_done(&app->rules, filter_scout_scene_scan_quiet(app))) {
        filter_scout_scene_scan_done(app);
    }
    app->phase++;
    filter_scout_scene_scan_refresh(app);
}

// OK always opens the results, so a scan nothing polled says "No reader seen". Back does too
// once a frame came in; before that it leaves, as from a scan started by mistake
static bool filter_scout_scene_scan_finish(FilterScoutApp* app, bool back) {
    filter_scout_scene_scan_stop(app);
    if(back && !app->rules.frames) return false;

    // Back from them goes home, not to the stopped scan
    scene_manager_set_scene_state(app->scene_manager, FilterScoutSceneResults, 0);
    scene_manager_search_and_switch_to_another_scene(app->scene_manager, FilterScoutSceneResults);
    return true;
}

// The engine just started
static void filter_scout_scene_scan_begin(FilterScoutApp* app) {
    scout_scan_set_dump(app->scan, scout_engine_get_dump(app->engine));
    app->scan_start_tick = furi_get_tick();
    app->last_command_tick = 0;
    app->scan_done = false;
    app->phase = 0;
    filter_scout_scene_scan_refresh(app);
    notification_message(app->notifications, &sequence_blink_start_cyan);
}

// Right: the same dump from the start. A start that fails says why, then the last scan's results
static void filter_scout_scene_scan_again(FilterScoutApp* app) {
    // No drain: a start resets the rules, and a failed one leaves the frames for the results
    scout_engine_stop(app->engine);
    if(filter_scout_scan_start(app, NULL)) {
        filter_scout_scene_scan_begin(app);
    } else {
        filter_scout_scene_scan_finish(app, false);
    }
}

void filter_scout_scene_scan_on_enter(void* context) {
    FilterScoutApp* app = context;
    filter_scout_scene_scan_begin(app);
    view_dispatcher_switch_to_view(app->view_dispatcher, FilterScoutViewScan);
}

bool filter_scout_scene_scan_on_event(void* context, SceneManagerEvent event) {
    FilterScoutApp* app = context;
    if(event.type == SceneManagerEventTypeTick) {
        filter_scout_scene_scan_tick(app);
        return true;
    }
    if(event.type == SceneManagerEventTypeBack) return filter_scout_scene_scan_finish(app, true);
    if(event.type != SceneManagerEventTypeCustom) return false;
    if(event.event == SCOUT_SCAN_EVENT_DONE) {
        if(!filter_scout_scene_scan_passed(app->scan_start_tick, FILTER_SCOUT_OK_DEAF_MS)) {
            return true;
        }
        return filter_scout_scene_scan_finish(app, false);
    }
    if(event.event == SCOUT_SCAN_EVENT_AGAIN) {
        filter_scout_scene_scan_again(app);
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
