#include "../airtag_reader_i.h"

void airtag_reader_scene_link_on_enter(void* context) {
    AirtagReader* app = context;

    widget_add_text_scroll_element(app->widget, TEXT_AREA_FULL, tag_reader_get_url(app->reader));
    view_dispatcher_switch_to_view(app->view_dispatcher, AirtagReaderViewWidget);
}

bool airtag_reader_scene_link_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

void airtag_reader_scene_link_on_exit(void* context) {
    AirtagReader* app = context;
    widget_reset(app->widget);
}
