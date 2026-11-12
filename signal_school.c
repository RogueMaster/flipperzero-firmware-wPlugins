#include "signal_school_i.h"
#include "scenes/ss_scene.h"

static bool ss_custom_event_callback(void* context, uint32_t event) {
    SignalSchoolApp* app = context;
    return scene_manager_handle_custom_event(app->scene_manager, event);
}

static bool ss_navigation_event_callback(void* context) {
    SignalSchoolApp* app = context;
    return scene_manager_handle_back_event(app->scene_manager);
}

static SignalSchoolApp* signal_school_app_alloc(void) {
    SignalSchoolApp* app = malloc(sizeof(SignalSchoolApp));
    memset(app, 0, sizeof(SignalSchoolApp));

    app->gui = furi_record_open(RECORD_GUI);
    app->view_dispatcher = view_dispatcher_alloc();
    app->scene_manager = scene_manager_alloc(&ss_scene_handlers, app);
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_custom_event_callback(app->view_dispatcher, ss_custom_event_callback);
    view_dispatcher_set_navigation_event_callback(
        app->view_dispatcher, ss_navigation_event_callback);
    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);

    app->widget = widget_alloc();
    view_dispatcher_add_view(app->view_dispatcher, SsViewIdWidget, widget_get_view(app->widget));
    app->submenu = submenu_alloc();
    view_dispatcher_add_view(app->view_dispatcher, SsViewIdSubmenu, submenu_get_view(app->submenu));

    return app;
}

static void signal_school_app_free(SignalSchoolApp* app) {
    view_dispatcher_remove_view(app->view_dispatcher, SsViewIdSubmenu);
    submenu_free(app->submenu);
    view_dispatcher_remove_view(app->view_dispatcher, SsViewIdWidget);
    widget_free(app->widget);

    scene_manager_free(app->scene_manager);
    view_dispatcher_free(app->view_dispatcher);
    furi_record_close(RECORD_GUI);
    free(app);
}

int32_t signal_school_app(void* p) {
    UNUSED(p);
    SignalSchoolApp* app = signal_school_app_alloc();
    scene_manager_next_scene(app->scene_manager, SsScene_about);
    view_dispatcher_run(app->view_dispatcher);
    signal_school_app_free(app);
    return 0;
}
