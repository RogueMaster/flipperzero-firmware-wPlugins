#include "filter_scout_i.h"

void filter_scout_view_callback(void* context, uint32_t event) {
    FilterScoutApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, event);
}

static const char* filter_scout_start_error_text(ScoutStartResult result) {
    switch(result) {
    case ScoutStartNoMemory:
        return "Not enough memory.\nReboot and try again.";
    case ScoutStartFileError:
        return "Can't load the file.\nIs it a valid dump?";
    case ScoutStartUnsupported:
        return "Pick an Ultralight or\na Classic dump.";
    case ScoutStartBusy:
        return FILTER_SCOUT_NFC_BUSY;
    case ScoutStartOk:
        break;
    }
    return "Can't start";
}

void filter_scout_error_dialog(FilterScoutApp* app, const char* header, const char* text) {
    DialogMessage* message = dialog_message_alloc();
    dialog_message_set_header(message, header, 64, 3, AlignCenter, AlignTop);
    dialog_message_set_text(message, text, 64, 32, AlignCenter, AlignCenter);
    dialog_message_set_buttons(message, NULL, "OK", NULL);
    dialog_message_show(app->dialogs, message);
    dialog_message_free(message);
}

bool filter_scout_scan_start(FilterScoutApp* app, const char* path) {
    const ScoutStartResult result =
        scout_engine_start(app->engine, path ? path : furi_string_get_cstr(app->scan_path));
    if(result != ScoutStartOk) {
        filter_scout_error_dialog(app, "Can't scan", filter_scout_start_error_text(result));
        return false;
    }

    // Only a dump that started: a failed start leaves Again on the last one
    if(path) furi_string_set_str(app->scan_path, path);
    const ScoutDump* dump = scout_engine_get_dump(app->engine);
    scout_rules_reset(
        &app->rules,
        dump->reader,
        scout_dump_version_ok(dump),
        dump->sak,
        scout_engine_sees_unanswered());
    return true;
}

bool filter_scout_scan_own_dump(const FilterScoutApp* app) {
    return !furi_string_start_with_str(app->scan_path, APP_ASSETS_PATH(""));
}

bool filter_scout_row_page(uint32_t filters, uint32_t row, uint32_t extra_page, uint32_t* page) {
    const ScoutFilter filter = scout_rules_nth_filter(filters, row);
    if(filter < ScoutFilterCount) {
        *page = filter;
    } else if(row == (uint32_t)__builtin_popcount(filters)) {
        *page = extra_page;
    } else {
        // No such row: a stray event, like a second OK from the scan
        return false;
    }
    return true;
}

bool filter_scout_row_is_again(uint32_t filters, uint32_t row) {
    return row == (uint32_t)__builtin_popcount(filters) + 1U;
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
    app->scan_path = furi_string_alloc();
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
    // Emulation and the tester first: their threads must be gone before anything they touch
    scout_engine_free(app->engine);
    if(app->tester) scout_tester_free(app->tester);

    view_dispatcher_remove_view(app->view_dispatcher, FilterScoutViewMenu);
    view_dispatcher_remove_view(app->view_dispatcher, FilterScoutViewScan);
    view_dispatcher_remove_view(app->view_dispatcher, FilterScoutViewText);
    scout_menu_free(app->menu);
    scout_scan_free(app->scan);
    scout_text_free(app->text_view);
    scene_manager_free(app->scene_manager);
    view_dispatcher_free(app->view_dispatcher);

    furi_string_free(app->path);
    furi_string_free(app->scan_path);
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
