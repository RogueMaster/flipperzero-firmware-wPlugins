#include "../filter_scout_i.h"

// Test tag's live screen: waits for a tag, runs the filters on it, then waits for OK.
// Scene state: the tester's state at the last tick, to notify once per change, plus this flag
// once Back asked the tester to stop. Done in the low bits means its dialog already ran: on_exit
// relies on it
#define FILTER_SCOUT_TAG_TEST_LEAVING (0x100U)
_Static_assert(ScoutTesterError < FILTER_SCOUT_TAG_TEST_LEAVING, "states stay below the flag");

static uint32_t filter_scout_scene_tag_test_state(FilterScoutApp* app) {
    return scene_manager_get_scene_state(app->scene_manager, FilterScoutSceneTagTest);
}

// The chips: filled when the filter caught the tag, "?" until it is tested and settled
static void filter_scout_scene_tag_test_refresh(
    FilterScoutApp* app,
    ScoutTesterState state,
    uint32_t tested) {
    ScoutScanStatus status = {.state = ScoutScanStateWaiting};
    if(state == ScoutTesterTesting) status.state = ScoutScanStateTalking;
    if(state == ScoutTesterDone) status.state = ScoutScanStateDone;
    for(size_t i = 0; i < ScoutFilterCount; i++) {
        if(!(tested & SCOUT_FILTER_BIT(i))) continue;
        const ScoutTagScore score = scout_tag_score(&app->tag, i);
        if(score.outcome == ScoutTagUnknown) continue;
        status.watched |= SCOUT_FILTER_BIT(i);
        status.hits[i] = score.outcome != ScoutTagPass;
    }
    scout_scan_update(app->scan, &status, app->phase);
}

// On the reader picked: Again tests on the same one
static void filter_scout_scene_tag_test_start(FilterScoutApp* app) {
    const ScoutReader reader =
        scene_manager_get_scene_state(app->scene_manager, FilterScoutSceneReaders);
    scout_scan_set_tag(app->scan, reader, "");
    scene_manager_set_scene_state(app->scene_manager, FilterScoutSceneTagTest, ScoutTesterWaiting);
    app->phase = 0;
    scout_tester_start(app->tester, &app->tag, reader);
    notification_message(app->notifications, &sequence_blink_start_cyan);
    filter_scout_scene_tag_test_refresh(app, ScoutTesterWaiting, 0);
}

// The tag needs page 3 back, and the user may never open the page that says so. Only OK closes
// it: a Back meant for the screen during the restore must not dismiss the one place the old value
// shows
static void filter_scout_scene_tag_test_unrestored(FilterScoutApp* app) {
    if(!scout_tag_unrestored(&app->tag)) return;
    char uid[SCOUT_TAG_UID_TEXT_MAX];
    char old[SCOUT_TAG_PAGE_TEXT_MAX];
    char text[SCOUT_TAG_UID_TEXT_MAX + SCOUT_TAG_PAGE_TEXT_MAX + 32];
    scout_tag_uid_format(&app->tag.card, uid, sizeof(uid));
    scout_tag_page_format(app->tag.otp.before, old, sizeof(old));
    snprintf(text, sizeof(text), "UID %s\nIt was %s.\nWrite it back.", uid, old);
    notification_message(app->notifications, &sequence_error);
    DialogMessage* message = dialog_message_alloc();
    dialog_message_set_header(message, FILTER_SCOUT_UNRESTORED, 64, 3, AlignCenter, AlignTop);
    dialog_message_set_text(message, text, 64, 32, AlignCenter, AlignCenter);
    dialog_message_set_buttons(message, NULL, "OK", NULL);
    DialogMessageButton button;
    do {
        button = dialog_message_show(app->dialogs, message);
    } while(button == DialogMessageButtonBack);
    dialog_message_free(message);
}

// What changed since the last tick: the tag found, the test done, or the chip refused. False
// once it left the scene
static bool filter_scout_scene_tag_test_changed(FilterScoutApp* app, ScoutTesterState state) {
    if(state == filter_scout_scene_tag_test_state(app)) return true;
    scene_manager_set_scene_state(app->scene_manager, FilterScoutSceneTagTest, state);

    if(state == ScoutTesterBusy || state == ScoutTesterError) {
        notification_message(app->notifications, &sequence_blink_stop);
        filter_scout_error_dialog(
            app,
            "Can't test",
            state == ScoutTesterBusy ? FILTER_SCOUT_NFC_BUSY : "NFC error.\nTry again.");
        scene_manager_previous_scene(app->scene_manager);
        return false;
    }
    if(state == ScoutTesterTesting) {
        char uid[SCOUT_TAG_UID_TEXT_MAX];
        scout_tag_uid_format(&app->tag.card, uid, sizeof(uid));
        scout_scan_set_tag(app->scan, app->tag.reader, uid);
        notification_message(app->notifications, &sequence_single_vibro);
    } else if(state == ScoutTesterDone) {
        notification_message(app->notifications, &sequence_blink_stop);
        notification_message(app->notifications, &sequence_double_vibro);
        filter_scout_scene_tag_test_unrestored(app);
    }
    return true;
}

static void filter_scout_scene_tag_test_tick(FilterScoutApp* app) {
    const uint32_t seen = filter_scout_scene_tag_test_state(app);
    uint32_t tested = 0;
    if(seen & FILTER_SCOUT_TAG_TEST_LEAVING) {
        if(!scout_tester_running(app->tester)) {
            scene_manager_previous_scene(app->scene_manager);
            return;
        }
        // The waves go on through the restore, so the screen doesn't look hung
        scout_tester_state(app->tester, &tested);
        app->phase++;
        filter_scout_scene_tag_test_refresh(app, seen & ~FILTER_SCOUT_TAG_TEST_LEAVING, tested);
        return;
    }
    const ScoutTesterState state = scout_tester_state(app->tester, &tested);
    if(!filter_scout_scene_tag_test_changed(app, state)) return;
    app->phase++;
    filter_scout_scene_tag_test_refresh(app, state, tested);
}

// Vizit's OTP write test and its restore finish first, up to about 5 s, waited for on ticks.
// Not joined: an app thread stuck in join stops draining input, the GUI thread blocks on it and
// the restore dialog deadlocks
static bool filter_scout_scene_tag_test_back(FilterScoutApp* app) {
    const uint32_t state = filter_scout_scene_tag_test_state(app);
    if(state & FILTER_SCOUT_TAG_TEST_LEAVING) return true;
    if(!scout_tester_running(app->tester)) return false;
    scout_tester_cancel(app->tester);
    scene_manager_set_scene_state(
        app->scene_manager, FilterScoutSceneTagTest, state | FILTER_SCOUT_TAG_TEST_LEAVING);
    return true;
}

void filter_scout_scene_tag_test_on_enter(void* context) {
    FilterScoutApp* app = context;
    app->tester = scout_tester_alloc();
    filter_scout_scene_tag_test_start(app);
    view_dispatcher_switch_to_view(app->view_dispatcher, FilterScoutViewScan);
}

bool filter_scout_scene_tag_test_on_event(void* context, SceneManagerEvent event) {
    FilterScoutApp* app = context;
    if(event.type == SceneManagerEventTypeTick) {
        filter_scout_scene_tag_test_tick(app);
        return true;
    }
    if(event.type == SceneManagerEventTypeBack) return filter_scout_scene_tag_test_back(app);
    if(event.type != SceneManagerEventTypeCustom) return false;
    // OK and Right wait until the screen showed the end, and with it a failed restore's dialog
    if(filter_scout_scene_tag_test_state(app) != ScoutTesterDone) return true;
    if(event.event == SCOUT_SCAN_EVENT_DONE) {
        // Results open on the first row; the switch drops the test, so Back goes home
        scene_manager_set_scene_state(app->scene_manager, FilterScoutSceneTagResults, 0);
        scene_manager_search_and_switch_to_another_scene(
            app->scene_manager, FilterScoutSceneTagResults);
        return true;
    }
    if(event.event == SCOUT_SCAN_EVENT_AGAIN) {
        filter_scout_scene_tag_test_start(app);
        return true;
    }
    return false;
}

void filter_scout_scene_tag_test_on_exit(void* context) {
    FilterScoutApp* app = context;
    // Done told the user already; any other way out tells them here, once the thread ended
    const bool told = (filter_scout_scene_tag_test_state(app) & ~FILTER_SCOUT_TAG_TEST_LEAVING) ==
                      ScoutTesterDone;
    scout_tester_free(app->tester);
    app->tester = NULL;
    notification_message(app->notifications, &sequence_blink_stop);
    if(!told) filter_scout_scene_tag_test_unrestored(app);
}
