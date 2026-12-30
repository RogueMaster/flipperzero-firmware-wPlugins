#include "paxton_app.h"

static bool paxton_app_custom_event_callback(void* context, uint32_t event) {
    PaxtonApp* app = context;
    return scene_manager_handle_custom_event(app->scene_manager, event);
}

static bool paxton_app_back_event_callback(void* context) {
    PaxtonApp* app = context;
    return scene_manager_handle_back_event(app->scene_manager);
}

static void paxton_app_tick_event_callback(void* context) {
    PaxtonApp* app = context;
    scene_manager_handle_tick_event(app->scene_manager);
}

void paxton_app_set_fob(PaxtonApp* app, const PaxtonFob* fob, const char* path) {
    app->fob = *fob;
    paxton_fob_info(&app->fob, &app->info);
    furi_string_set(app->path, path ? path : "");
}

bool paxton_app_open(PaxtonApp* app, const char* path) {
    PaxtonFob fob;
    if(!paxton_file_load(app->storage, path, &fob)) {
        dialog_message_show_storage_error(
            app->dialogs,
            storage_common_exists(app->storage, path) ? "Damaged, or not\na fob file" :
                                                        "Could not open\nthe file");
        return false;
    }
    paxton_app_set_fob(app, &fob, path);
    return true;
}

void paxton_app_show(PaxtonApp* app) {
    paxton_view_set(app->view, &app->screen);
    view_dispatcher_switch_to_view(app->view_dispatcher, PaxtonAppViewScreen);
}

void paxton_app_submenu_callback(void* context, uint32_t index) {
    PaxtonApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, index);
}

void paxton_app_done(PaxtonApp* app, PaxtonMessage message) {
    scene_manager_set_scene_state(app->scene_manager, PaxtonSceneDone, message);
    scene_manager_next_scene(app->scene_manager, PaxtonSceneDone);
}

void paxton_app_export(PaxtonApp* app) {
    switch(paxton_file_export(app->storage, &app->info)) {
    case PaxtonExportFailed:
        dialog_message_show_storage_error(app->dialogs, "Could not write\nthe key");
        break;
    case PaxtonExportNameTaken:
        dialog_message_show_storage_error(
            app->dialogs, "Key name is taken.\nRename or delete\nthe old key");
        break;
    case PaxtonExportDone:
        notification_message(app->notifications, &sequence_success);
        paxton_app_done(app, PaxtonMessageExported);
        break;
    case PaxtonExportExists:
        paxton_app_done(app, PaxtonMessageExportedBefore);
        break;
    }
}

static PaxtonApp* paxton_app_alloc(void) {
    PaxtonApp* app = malloc(sizeof(PaxtonApp));

    app->gui = furi_record_open(RECORD_GUI);
    app->storage = furi_record_open(RECORD_STORAGE);
    app->dialogs = furi_record_open(RECORD_DIALOGS);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);
    app->path = furi_string_alloc();

    app->scene_manager = scene_manager_alloc(&paxton_scene_handlers, app);
    app->view_dispatcher = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_custom_event_callback(
        app->view_dispatcher, paxton_app_custom_event_callback);
    view_dispatcher_set_navigation_event_callback(
        app->view_dispatcher, paxton_app_back_event_callback);
    view_dispatcher_set_tick_event_callback(
        app->view_dispatcher, paxton_app_tick_event_callback, furi_ms_to_ticks(PAXTON_TICK_MS));
    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);

    app->submenu = submenu_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, PaxtonAppViewSubmenu, submenu_get_view(app->submenu));
    app->text_input = text_input_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, PaxtonAppViewTextInput, text_input_get_view(app->text_input));
    app->widget = widget_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, PaxtonAppViewWidget, widget_get_view(app->widget));
    app->view = paxton_view_alloc(app->view_dispatcher);
    view_dispatcher_add_view(
        app->view_dispatcher, PaxtonAppViewScreen, paxton_view_get_view(app->view));

    return app;
}

static void paxton_app_free(PaxtonApp* app) {
    view_dispatcher_remove_view(app->view_dispatcher, PaxtonAppViewSubmenu);
    view_dispatcher_remove_view(app->view_dispatcher, PaxtonAppViewTextInput);
    view_dispatcher_remove_view(app->view_dispatcher, PaxtonAppViewWidget);
    view_dispatcher_remove_view(app->view_dispatcher, PaxtonAppViewScreen);
    submenu_free(app->submenu);
    text_input_free(app->text_input);
    widget_free(app->widget);
    paxton_view_free(app->view);

    view_dispatcher_free(app->view_dispatcher);
    scene_manager_free(app->scene_manager);
    furi_string_free(app->path);

    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_DIALOGS);
    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_GUI);
    free(app);
}

int32_t paxton_scribe_app(void* p) {
    PaxtonApp* app = paxton_app_alloc();

    scene_manager_next_scene(app->scene_manager, PaxtonSceneStart);

    // Opened on a file, as "loader open" in the CLI can do
    const char* path = p;
    if(path && path[0] && paxton_app_open(app, path)) {
        scene_manager_next_scene(app->scene_manager, PaxtonSceneFob);
    }

    view_dispatcher_run(app->view_dispatcher);

    // The loader can close the app on any screen, also while it reads
    scene_manager_stop(app->scene_manager);
    paxton_app_free(app);
    return 0;
}
