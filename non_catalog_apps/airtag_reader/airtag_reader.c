#include "airtag_reader_i.h"

#include <furi.h>

static bool airtag_reader_custom_event_callback(void* context, uint32_t event) {
    AirtagReader* app = context;
    return scene_manager_handle_custom_event(app->scene_manager, event);
}

static bool airtag_reader_back_event_callback(void* context) {
    AirtagReader* app = context;
    return scene_manager_handle_back_event(app->scene_manager);
}

static AirtagReader* airtag_reader_alloc(void) {
    AirtagReader* app = malloc(sizeof(AirtagReader));

    app->gui = furi_record_open(RECORD_GUI);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);
    app->scene_manager = scene_manager_alloc(&airtag_reader_scene_handlers, app);

    app->view_dispatcher = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_custom_event_callback(
        app->view_dispatcher, airtag_reader_custom_event_callback);
    view_dispatcher_set_navigation_event_callback(
        app->view_dispatcher, airtag_reader_back_event_callback);

    app->submenu = submenu_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, AirtagReaderViewSubmenu, submenu_get_view(app->submenu));
    app->popup = popup_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, AirtagReaderViewPopup, popup_get_view(app->popup));
    app->widget = widget_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, AirtagReaderViewWidget, widget_get_view(app->widget));

    app->reader = tag_reader_alloc();

    return app;
}

static void airtag_reader_free(AirtagReader* app) {
    tag_reader_free(app->reader);

    view_dispatcher_remove_view(app->view_dispatcher, AirtagReaderViewSubmenu);
    submenu_free(app->submenu);
    view_dispatcher_remove_view(app->view_dispatcher, AirtagReaderViewPopup);
    popup_free(app->popup);
    view_dispatcher_remove_view(app->view_dispatcher, AirtagReaderViewWidget);
    widget_free(app->widget);

    view_dispatcher_free(app->view_dispatcher);
    scene_manager_free(app->scene_manager);

    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_GUI);

    free(app);
}

int32_t airtag_reader_app(void* p) {
    UNUSED(p);

    AirtagReader* app = airtag_reader_alloc();

    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);
    scene_manager_next_scene(app->scene_manager, AirtagReaderSceneStart);
    view_dispatcher_run(app->view_dispatcher);

    airtag_reader_free(app);

    return 0;
}
