#include "../airtag_reader_i.h"

static void
    airtag_reader_scene_error_button_callback(GuiButtonType button, InputType type, void* context) {
    UNUSED(button);
    AirtagReader* app = context;
    if(type == InputTypeShort) {
        view_dispatcher_send_custom_event(app->view_dispatcher, AirtagReaderEventRetry);
    }
}

void airtag_reader_scene_error_on_enter(void* context) {
    AirtagReader* app = context;

    widget_add_string_element(
        app->widget, 64, 6, AlignCenter, AlignTop, FontPrimary, "No link found");
    widget_add_string_multiline_element(
        app->widget,
        64,
        33,
        AlignCenter,
        AlignCenter,
        FontSecondary,
        "This is not an AirTag,\nor it could not be read");
    widget_add_button_element(
        app->widget, GuiButtonTypeLeft, "Retry", airtag_reader_scene_error_button_callback, app);
    view_dispatcher_switch_to_view(app->view_dispatcher, AirtagReaderViewWidget);
}

bool airtag_reader_scene_error_on_event(void* context, SceneManagerEvent event) {
    AirtagReader* app = context;

    if(event.type == SceneManagerEventTypeBack) {
        return scene_manager_search_and_switch_to_previous_scene(
            app->scene_manager, AirtagReaderSceneStart);
    } else if(event.type == SceneManagerEventTypeCustom && event.event == AirtagReaderEventRetry) {
        return scene_manager_previous_scene(app->scene_manager);
    }

    return false;
}

void airtag_reader_scene_error_on_exit(void* context) {
    AirtagReader* app = context;
    widget_reset(app->widget);
}
