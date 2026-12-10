#include "filter_scout_i.h"

void filter_scout_view_callback(void* context, uint32_t event) {
    FilterScoutApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, event);
}

static bool filter_scout_custom_event_callback(void* context, uint32_t event) {
    FilterScoutApp* app = context;
    return scene_manager_handle_custom_event(app->scene_manager, event);
}

static bool filter_scout_back_event_callback(void* context) {
    FilterScoutApp* app = context;
    return scene_manager_handle_back_event(app->scene_manager);
}

static void filter_scout_tick_event_callback(void* context) {
    FilterScoutApp* app = context;
    scene_manager_handle_tick_event(app->scene_manager);
}

static FilterScoutApp* filter_scout_alloc(void) {
    FilterScoutApp* app = malloc(sizeof(FilterScoutApp));
    memset(app, 0, sizeof(FilterScoutApp));

    app->gui = furi_record_open(RECORD_GUI);
    app->dialogs = furi_record_open(RECORD_DIALOGS);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);
    app->engine = scout_engine_alloc();
    app->path = furi_string_alloc();
    app->text = furi_string_alloc();

    app->view_dispatcher = view_dispatcher_alloc();
    app->scene_manager = scene_manager_alloc(&filter_scout_scene_handlers, app);
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_custom_event_callback(
        app->view_dispatcher, filter_scout_custom_event_callback);
    view_dispatcher_set_navigation_event_callback(
        app->view_dispatcher, filter_scout_back_event_callback);
    view_dispatcher_set_tick_event_callback(
        app->view_dispatcher, filter_scout_tick_event_callback, FILTER_SCOUT_TICK_MS);

    app->menu = scout_menu_alloc();
    scout_menu_set_callback(app->menu, filter_scout_view_callback, app);
    view_dispatcher_add_view(
        app->view_dispatcher, FilterScoutViewMenu, scout_menu_get_view(app->menu));

    app->scan = scout_scan_alloc();
    scout_scan_set_callback(app->scan, filter_scout_view_callback, app);
    view_dispatcher_add_view(
        app->view_dispatcher, FilterScoutViewScan, scout_scan_get_view(app->scan));

    app->text_view = scout_text_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, FilterScoutViewText, scout_text_get_view(app->text_view));

    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);
    return app;
}

static void filter_scout_free(FilterScoutApp* app) {
    // Emulation first: the NFC worker must be gone before anything it touches
    scout_engine_free(app->engine);

    view_dispatcher_remove_view(app->view_dispatcher, FilterScoutViewMenu);
    view_dispatcher_remove_view(app->view_dispatcher, FilterScoutViewScan);
    view_dispatcher_remove_view(app->view_dispatcher, FilterScoutViewText);
    scout_menu_free(app->menu);
    scout_scan_free(app->scan);
    scout_text_free(app->text_view);
    scene_manager_free(app->scene_manager);
    view_dispatcher_free(app->view_dispatcher);

    furi_string_free(app->path);
    furi_string_free(app->text);
    notification_message(app->notifications, &sequence_blink_stop);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_DIALOGS);
    furi_record_close(RECORD_GUI);
    free(app);
}

int32_t filter_scout_app(void* p) {
    UNUSED(p);
    FilterScoutApp* app = filter_scout_alloc();
    scene_manager_next_scene(app->scene_manager, FilterScoutSceneStart);
    view_dispatcher_run(app->view_dispatcher);
    filter_scout_free(app);
    return 0;
}
