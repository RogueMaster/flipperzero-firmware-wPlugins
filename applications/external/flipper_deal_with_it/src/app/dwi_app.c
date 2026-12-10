#include "include/app/dwi_app.h"

#include "include/app/dwi_scenes.h"
#include "include/platform/dwi_storage.h"

#include <furi.h>
#include <string.h>

static bool custom_event_cb(void* context, uint32_t event) {
    DwiApp* app = context;
    return scene_manager_handle_custom_event(app->scene_manager, event);
}

static bool back_event_cb(void* context) {
    DwiApp* app = context;
    return scene_manager_handle_back_event(app->scene_manager);
}

static DwiApp* app_alloc(void) {
    DwiApp* app = malloc(sizeof(*app));
    memset(app, 0, sizeof(*app));
    dwi_storage_load_settings(&app->settings);
    app->gui = furi_record_open(RECORD_GUI);
    app->notification = furi_record_open(RECORD_NOTIFICATION);
    app->view_dispatcher = view_dispatcher_alloc();
    app->scene_manager = scene_manager_alloc(&dwi_scene_handlers, app);
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_custom_event_callback(app->view_dispatcher, custom_event_cb);
    view_dispatcher_set_navigation_event_callback(app->view_dispatcher, back_event_cb);
    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);

    app->submenu = submenu_alloc();
    view_dispatcher_add_view(app->view_dispatcher, DwiViewIdMenu, submenu_get_view(app->submenu));
    app->generate = dwi_view_generate_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, DwiViewIdGenerate, dwi_view_generate_get_view(app->generate));
    app->settings_list = variable_item_list_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, DwiViewIdSettings, variable_item_list_get_view(app->settings_list));
    app->message = widget_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, DwiViewIdMessage, widget_get_view(app->message));
    return app;
}

static void app_free(DwiApp* app) {
    view_dispatcher_remove_view(app->view_dispatcher, DwiViewIdMenu);
    view_dispatcher_remove_view(app->view_dispatcher, DwiViewIdGenerate);
    view_dispatcher_remove_view(app->view_dispatcher, DwiViewIdSettings);
    view_dispatcher_remove_view(app->view_dispatcher, DwiViewIdMessage);
    submenu_free(app->submenu);
    dwi_view_generate_free(app->generate);
    variable_item_list_free(app->settings_list);
    widget_free(app->message);
    scene_manager_free(app->scene_manager);
    view_dispatcher_free(app->view_dispatcher);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_GUI);
    free(app);
}

int32_t dwi_app(void* p) {
    UNUSED(p);
    DwiApp* app = app_alloc();
    scene_manager_next_scene(app->scene_manager, DwiSceneMenu);
    view_dispatcher_run(app->view_dispatcher);
    app_free(app);
    return 0;
}
