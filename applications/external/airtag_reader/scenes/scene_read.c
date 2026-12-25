#include "../airtag_reader_i.h"

#include <airtag_reader_icons.h>

#define TEXT_X (89U)

static void airtag_reader_scene_read_reader_callback(TagReaderEvent event, void* context) {
    AirtagReader* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, AirtagReaderEventReader + event);
}

static void
    airtag_reader_scene_read_show(AirtagReader* app, const char* header, const char* text) {
    popup_set_header(app->popup, header, TEXT_X, 14, AlignCenter, AlignTop);
    popup_set_text(app->popup, text, TEXT_X, 28, AlignCenter, AlignTop);
}

void airtag_reader_scene_read_on_enter(void* context) {
    AirtagReader* app = context;

    popup_set_icon(app->popup, 0, 8, &I_hold_to_tag_48x48);
    airtag_reader_scene_read_show(app, "Searching", "Hold white side\nto Flipper's back");
    view_dispatcher_switch_to_view(app->view_dispatcher, AirtagReaderViewPopup);

    notification_message(app->notifications, &sequence_blink_start_cyan);

    tag_reader_set_callback(app->reader, airtag_reader_scene_read_reader_callback, app);
    tag_reader_start(app->reader);
}

bool airtag_reader_scene_read_on_event(void* context, SceneManagerEvent event) {
    AirtagReader* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;

    switch(event.event) {
    case AirtagReaderEventReader + TagReaderEventDetected:
        airtag_reader_scene_read_show(app, "Reading", "Don't move");
        tag_reader_read(app->reader);
        return true;

    case AirtagReaderEventReader + TagReaderEventLost:
        airtag_reader_scene_read_show(app, "Tag lost", "Hold it still\nand try again");
        tag_reader_start(app->reader);
        return true;

    case AirtagReaderEventReader + TagReaderEventSuccess:
        notification_message(app->notifications, &sequence_success);
        scene_manager_next_scene(app->scene_manager, AirtagReaderSceneResult);
        return true;

    case AirtagReaderEventReader + TagReaderEventNoLink:
        notification_message(app->notifications, &sequence_error);
        scene_manager_next_scene(app->scene_manager, AirtagReaderSceneError);
        return true;

    default:
        return false;
    }
}

void airtag_reader_scene_read_on_exit(void* context) {
    AirtagReader* app = context;

    tag_reader_stop(app->reader);
    notification_message(app->notifications, &sequence_blink_stop);
    popup_reset(app->popup);
}
