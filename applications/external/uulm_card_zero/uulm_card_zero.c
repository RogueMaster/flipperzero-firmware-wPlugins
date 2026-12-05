#include "uulm_card_zero_i.h"

static bool uulm_card_zero_custom_event_callback(void* context, uint32_t event) {
    UUlmCardZeroApp* app = context;
    return scene_manager_handle_custom_event(app->scene_manager, event);
}

static bool uulm_card_zero_back_event_callback(void* context) {
    UUlmCardZeroApp* app = context;
    return scene_manager_handle_back_event(app->scene_manager);
}

static UUlmCardZeroApp* uulm_card_zero_app_alloc(void) {
    UUlmCardZeroApp* app = malloc(sizeof(UUlmCardZeroApp));
    memset(app, 0, sizeof(UUlmCardZeroApp));

    app->gui = furi_record_open(RECORD_GUI);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);

    app->scene_manager = scene_manager_alloc(&uulm_card_zero_scene_handlers, app);
    app->view_dispatcher = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_custom_event_callback(
        app->view_dispatcher, uulm_card_zero_custom_event_callback);
    view_dispatcher_set_navigation_event_callback(
        app->view_dispatcher, uulm_card_zero_back_event_callback);
    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);

    app->submenu = submenu_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, UUlmCardZeroViewSubmenu, submenu_get_view(app->submenu));
    app->popup = popup_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, UUlmCardZeroViewPopup, popup_get_view(app->popup));
    app->widget = widget_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, UUlmCardZeroViewWidget, widget_get_view(app->widget));

    app->scanner = card_scanner_alloc();
    return app;
}

static void uulm_card_zero_app_free(UUlmCardZeroApp* app) {
    card_scanner_free(app->scanner);

    view_dispatcher_remove_view(app->view_dispatcher, UUlmCardZeroViewWidget);
    widget_free(app->widget);
    view_dispatcher_remove_view(app->view_dispatcher, UUlmCardZeroViewPopup);
    popup_free(app->popup);
    view_dispatcher_remove_view(app->view_dispatcher, UUlmCardZeroViewSubmenu);
    submenu_free(app->submenu);

    view_dispatcher_free(app->view_dispatcher);
    scene_manager_free(app->scene_manager);

    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_GUI);
    free(app);
}

int32_t uulm_card_zero_app(void* p) {
    UNUSED(p);

    UUlmCardZeroApp* app = uulm_card_zero_app_alloc();
    scene_manager_next_scene(app->scene_manager, UUlmCardZeroSceneStart);
    view_dispatcher_run(app->view_dispatcher);
    uulm_card_zero_app_free(app);
    return 0;
}
