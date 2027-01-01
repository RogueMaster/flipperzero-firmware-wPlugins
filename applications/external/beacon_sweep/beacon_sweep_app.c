#include <furi.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>

#include "beacon_sweep_types.h"
#include "logger.h"
#include "notifier.h"
#include "scanner_engine.h"
#include "views/live_list_view.h"
#include "views/detail_view.h"
#include "views/settings_view.h"

#define TAG "BeaconSweepApp"

typedef enum {
    ViewIdLiveList = 0,
    ViewIdDetail,
    ViewIdSettings,
} BeaconViewId;

typedef struct {
    Gui* gui;
    ViewDispatcher* view_dispatcher;

    BeaconStore* store;
    BeaconLogger* logger;
    BeaconNotifier* notifier;
    ScannerEngine* engine;
    BeaconSweepConfig config;

    LiveListView* live_list_view;
    DetailView* detail_view;
    SettingsView* settings_view;

    BeaconViewId current_view;
} BeaconSweepApp;

/* ---------------- View Callbacks ---------------- */

static void app_refresh_live_list(BeaconSweepApp* app) {
    ScannerStatus st;
    scanner_engine_get_status(app->engine, &st);
    live_list_view_refresh(app->live_list_view, app->store, &st);
}

static void app_on_select_finding(size_t index, void* context) {
    BeaconSweepApp* app = context;
    BeaconFinding snapshot;
    bool valid = false;

    furi_mutex_acquire(app->store->mutex, FuriWaitForever);
    if(index < app->store->count) {
        snapshot = app->store->items[index];
        valid = true;
    }
    furi_mutex_release(app->store->mutex);

    if(valid) {
        detail_view_set_finding(app->detail_view, &snapshot);
        app->current_view = ViewIdDetail;
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewIdDetail);
    }
}

static void app_on_open_menu(void* context) {
    BeaconSweepApp* app = context;
    ScannerStatus st;
    scanner_engine_get_status(app->engine, &st);
    scanner_engine_get_config(app->engine, &app->config);
    settings_view_sync_state(app->settings_view, st.state, &app->config);
    app->current_view = ViewIdSettings;
    view_dispatcher_switch_to_view(app->view_dispatcher, ViewIdSettings);
}

static void app_on_toggle_pause(void* context) {
    BeaconSweepApp* app = context;
    ScannerStatus st;
    scanner_engine_get_status(app->engine, &st);
    if(st.state == ScanStateRunning) {
        scanner_engine_pause(app->engine);
    } else if(st.state == ScanStatePaused) {
        scanner_engine_resume(app->engine);
    } else {
        scanner_engine_start(app->engine);
    }
    app_refresh_live_list(app);
}

static void app_on_navigate_list(void* context) {
    BeaconSweepApp* app = context;
    app_refresh_live_list(app);
}

static void app_on_scan_state_change(ScanState new_state, void* context) {
    BeaconSweepApp* app = context;
    if(new_state == ScanStateRunning) {
        scanner_engine_start(app->engine);
    } else if(new_state == ScanStatePaused) {
        scanner_engine_pause(app->engine);
    } else {
        scanner_engine_stop(app->engine);
    }
}

static void app_on_config_change(const BeaconSweepConfig* new_config, void* context) {
    BeaconSweepApp* app = context;
    bool prev_log = app->config.sd_logging_enabled;
    app->config = *new_config;
    scanner_engine_set_config(app->engine, &app->config);

    if(prev_log != app->config.sd_logging_enabled) {
        beacon_logger_set_enabled(app->logger, app->config.sd_logging_enabled);
    }
}

static void app_on_clear_list(void* context) {
    BeaconSweepApp* app = context;
    beacon_store_clear(app->store);
    app_refresh_live_list(app);
}

/* ---------------- Dispatcher Callbacks ---------------- */

static bool app_navigation_event_cb(void* context) {
    BeaconSweepApp* app = context;
    if(app->current_view == ViewIdDetail || app->current_view == ViewIdSettings) {
        app->current_view = ViewIdLiveList;
        app_refresh_live_list(app);
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewIdLiveList);
        return true;
    }
    /* Back on LiveList exits cleanly */
    view_dispatcher_stop(app->view_dispatcher);
    return true;
}

static void app_tick_event_cb(void* context) {
    BeaconSweepApp* app = context;
    if(app->current_view == ViewIdLiveList) {
        app_refresh_live_list(app);
    }
}

/* ---------------- App Lifecycle ---------------- */

static BeaconSweepApp* beacon_sweep_app_alloc(void) {
    BeaconSweepApp* app = malloc(sizeof(BeaconSweepApp));
    furi_check(app != NULL);
    memset(app, 0, sizeof(BeaconSweepApp));

    beacon_config_set_defaults(&app->config);

    app->store = beacon_store_alloc();
    app->logger = beacon_logger_alloc();
    if(app->config.sd_logging_enabled) {
        beacon_logger_set_enabled(app->logger, true);
    }

    app->notifier = beacon_notifier_alloc();
    app->engine = scanner_engine_alloc(app->store, app->logger, app->notifier, &app->config);

    app->gui = furi_record_open(RECORD_GUI);
    app->view_dispatcher = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_navigation_event_callback(app->view_dispatcher, app_navigation_event_cb);
    view_dispatcher_set_tick_event_callback(app->view_dispatcher, app_tick_event_cb, 250);
    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);

    /* Allocate and register views */
    app->live_list_view = live_list_view_alloc();
    live_list_view_set_callbacks(
        app->live_list_view,
        app_on_select_finding,
        app_on_open_menu,
        app_on_toggle_pause,
        app_on_navigate_list,
        app);
    view_dispatcher_add_view(
        app->view_dispatcher, ViewIdLiveList, live_list_view_get_view(app->live_list_view));

    app->detail_view = detail_view_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, ViewIdDetail, detail_view_get_view(app->detail_view));

    app->settings_view = settings_view_alloc(&app->config);
    SettingsViewCallbacks settings_cbs = {
        .on_scan_state_change = app_on_scan_state_change,
        .on_config_change = app_on_config_change,
        .on_clear_list = app_on_clear_list,
    };
    settings_view_set_callbacks(app->settings_view, &settings_cbs, app);
    view_dispatcher_add_view(
        app->view_dispatcher, ViewIdSettings, settings_view_get_view(app->settings_view));

    app->current_view = ViewIdLiveList;
    view_dispatcher_switch_to_view(app->view_dispatcher, ViewIdLiveList);

    /* Start sweeping immediately */
    scanner_engine_start(app->engine);

    return app;
}

static void beacon_sweep_app_free(BeaconSweepApp* app) {
    if(!app) return;

    /* Stop scanner engine first so radios are cleanly deinitialized */
    scanner_engine_free(app->engine);

    /* Reset and free LED/speaker/vibro notifier */
    beacon_notifier_free(app->notifier);

    /* Flush and close CSV log */
    beacon_logger_free(app->logger);

    /* Tear down GUI */
    view_dispatcher_remove_view(app->view_dispatcher, ViewIdLiveList);
    view_dispatcher_remove_view(app->view_dispatcher, ViewIdDetail);
    view_dispatcher_remove_view(app->view_dispatcher, ViewIdSettings);

    live_list_view_free(app->live_list_view);
    detail_view_free(app->detail_view);
    settings_view_free(app->settings_view);

    view_dispatcher_free(app->view_dispatcher);
    furi_record_close(RECORD_GUI);

    beacon_store_free(app->store);
    free(app);
}

int32_t beacon_sweep_app(void* p) {
    UNUSED(p);
    FURI_LOG_I(TAG, "Starting Sub-GHz Beacon Sweep");

    BeaconSweepApp* app = beacon_sweep_app_alloc();
    view_dispatcher_run(app->view_dispatcher);
    beacon_sweep_app_free(app);

    FURI_LOG_I(TAG, "Exited Sub-GHz Beacon Sweep cleanly");
    return 0;
}
