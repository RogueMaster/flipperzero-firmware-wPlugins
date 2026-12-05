#include "../uulm_card_zero_i.h"

/* Runs on the NFC worker thread: only hand the result over to the GUI thread. */
static void
    uulm_card_zero_scene_read_scanner_callback(CampusCardReadResult result, void* context) {
    UUlmCardZeroApp* app = context;
    app->read_result = result;
    view_dispatcher_send_custom_event(app->view_dispatcher, UUlmCardZeroCustomEventCardRead);
}

void uulm_card_zero_scene_read_on_enter(void* context) {
    UUlmCardZeroApp* app = context;
    Popup* popup = app->popup;

    /* Text left, card right; both centered vertically on the 64 px screen. */
    popup_set_header(popup, "Reading", 39, 12, AlignCenter, AlignTop);
    popup_set_text(
        popup, "Hold card to\nthe back of\nyour Flipper", 39, 25, AlignCenter, AlignTop);
    popup_set_icon(popup, 78, 16, &I_NfcCard_48x32);
    view_dispatcher_switch_to_view(app->view_dispatcher, UUlmCardZeroViewPopup);

    card_scanner_start(app->scanner, &app->card, uulm_card_zero_scene_read_scanner_callback, app);
    notification_message(app->notifications, &sequence_blink_start_cyan);
}

bool uulm_card_zero_scene_read_on_event(void* context, SceneManagerEvent event) {
    UUlmCardZeroApp* app = context;
    if(event.type != SceneManagerEventTypeCustom ||
       event.event != UUlmCardZeroCustomEventCardRead) {
        return false;
    }

    if(app->read_result == CampusCardReadOk) {
        notification_message(app->notifications, &sequence_success);
        scene_manager_next_scene(app->scene_manager, UUlmCardZeroSceneResult);
    } else {
        notification_message(app->notifications, &sequence_error);
        scene_manager_next_scene(app->scene_manager, UUlmCardZeroSceneError);
    }
    return true;
}

void uulm_card_zero_scene_read_on_exit(void* context) {
    UUlmCardZeroApp* app = context;
    card_scanner_stop(app->scanner);
    notification_message(app->notifications, &sequence_blink_stop);
    popup_reset(app->popup);
}
