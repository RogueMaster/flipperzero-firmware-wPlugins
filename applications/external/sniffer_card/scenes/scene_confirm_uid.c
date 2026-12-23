#include "../sniffer_card_app.h"

void sniffer_card_app_scene_confirm_uid_on_enter(void* context) {
    SnifferCardApp* app = context;

    const bool is_classic = sniffer_card_identity_get_type(&app->target) != MfClassicTypeNum;

    SnifferCardResult result = {
        .glyph = is_classic ? InkGlyphCheck : InkGlyphCross,
        .left = {"Back", SnifferCardAppCustomEventExit},
    };

    sniffer_card_app_uid_text(
        app->target.uid, app->target.uid_len, result.header, sizeof(result.header));
    strlcpy(result.title, is_classic ? "Original card" : "Wrong card type", sizeof(result.title));

    const char* type_name = sniffer_card_identity_get_type_name(&app->target);
    const SnifferCardResultKey retry = {"Retry", SnifferCardAppCustomEventRetry};

    if(is_classic) {
        // The UID length is named because it decides which sniffer card can be used at all: these
        // cards are a 4-byte or a 7-byte part, and the write refuses the other.
        snprintf(
            result.detail,
            sizeof(result.detail),
            "%u-byte UID, %s\nUse a %u-byte sniffer",
            app->target.uid_len,
            type_name,
            app->target.uid_len);
        result.ok = (SnifferCardResultKey){"Set UID", SnifferCardAppCustomEventNext};
        result.right = retry;
    } else {
        snprintf(
            result.detail,
            sizeof(result.detail),
            "%u-byte UID, %s\nSniffing needs a Classic",
            app->target.uid_len,
            type_name);
        result.ok = retry;
    }

    sniffer_card_result_view_set(app->result_view, &result);

    view_dispatcher_switch_to_view(app->view_dispatcher, SnifferCardAppViewResult);
}

bool sniffer_card_app_scene_confirm_uid_on_event(void* context, SceneManagerEvent event) {
    SnifferCardApp* app = context;

    const bool leaving = event.type == SceneManagerEventTypeBack ||
                         (event.type == SceneManagerEventTypeCustom &&
                          event.event == SnifferCardAppCustomEventExit);

    if(leaving) {
        scene_manager_search_and_switch_to_previous_scene(
            app->scene_manager, SnifferCardAppSceneStart);
        return true;
    }

    if(event.type != SceneManagerEventTypeCustom) return false;

    if(event.event == SnifferCardAppCustomEventRetry) {
        scene_manager_previous_scene(app->scene_manager);
        return true;
    }

    if(event.event == SnifferCardAppCustomEventNext) {
        sniffer_card_poller_set_uid(app->poller, app->target.uid, app->target.uid_len);
        scene_manager_next_scene(app->scene_manager, SnifferCardAppSceneWriteUid);
        return true;
    }

    return false;
}

void sniffer_card_app_scene_confirm_uid_on_exit(void* context) {
    UNUSED(context);
}
