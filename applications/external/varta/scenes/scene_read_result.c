#include "../varta_app.h"
#include <dolphin/dolphin.h>

// What each verdict means, in the terms that say what to do about it. Title and detail together in
// one switch with every case named, so a verdict added later is a -Wswitch warning rather than a
// pair that drifts apart or a string that silently reads as another verdict's.
static VartaResultText varta_app_scene_read_result_text(VartaVerdict verdict) {
    switch(verdict) {
    case VartaVerdictGenuine:
        return (VartaResultText){InkGlyphCheck, "Genuine key", ""};
    case VartaVerdictOtherMarker:
        return (VartaResultText){InkGlyphCross, "Not a Varta key", "Block 6 holds\nanother word"};
    case VartaVerdictUnanswered:
        return (VartaResultText){
            InkGlyphUnknown, "No answer yet", "Only its own ID\ncame back. Retry"};
    case VartaVerdictLost:
        return (VartaResultText){InkGlyphUnknown, "Tag went away", "It stopped\nanswering. Retry"};
    case VartaVerdictOpen:
        return (
            VartaResultText){InkGlyphCross, "Unprotected clone", "A Varta ID with\nno password"};
    case VartaVerdictOtherRate:
        return (VartaResultText){InkGlyphCross, "Wrong bit rate", "A Varta ID, but\nnot at RF/64"};
    case VartaVerdictNotVarta:
        return (VartaResultText){InkGlyphCross, "Not a Varta ID", VARTA_PREFIX_WRONG};
    case VartaVerdictNotEm4100:
        return (VartaResultText){InkGlyphCross, "Not an EM4100", VARTA_PREFIX_NOT_EM};
    case VartaVerdictNoTag:
        return (VartaResultText){
            InkGlyphUnknown, "Nothing found", "Hold the key on the\nback of the Flipper"};
    }

    return (VartaResultText){InkGlyphUnknown, "Nothing found", ""};
}

void varta_app_scene_read_result_on_enter(void* context) {
    VartaApp* app = context;

    // Once, not every time the screen is come back to.
    const bool first =
        scene_manager_get_scene_state(app->scene_manager, VartaAppSceneReadResult) == 0;
    scene_manager_set_scene_state(app->scene_manager, VartaAppSceneReadResult, 1);

    const VartaResultText text = varta_app_scene_read_result_text(app->verdict);

    VartaResult result = {
        .header = "Read",
        .glyph = text.glyph,
        .title = text.title,
        .left = {"Back", VartaAppCustomEventExit},
    };
    strlcpy(result.detail, text.detail, sizeof(result.detail));

    // The ID heads the screen, as it does the key menu behind Use. One whose prefix is not ours is
    // still worth printing, as the one thing the user can look up.
    if(app->id_read) {
        FuriString* id = furi_string_alloc();
        varta_app_id_text(app, id);
        strlcpy(result.header, furi_string_get_cstr(id), sizeof(result.header));
        furi_string_free(id);
    }

    // Use is offered for any tag carrying an ID Varta issues, genuine or not: the ID is the whole
    // of what a key is built from, so a clone's is worth as much as a key's. With nothing to use,
    // trying again is what is left for OK.
    const VartaResultKey retry = {"Retry", VartaAppCustomEventRetry};

    if(varta_app_has_id(app)) {
        result.ok = (VartaResultKey){"Use", VartaAppCustomEventUse};
        result.right = retry;
    } else {
        result.ok = retry;
    }

    varta_result_view_set(app->result_view, &result);

    if(first) {
        notification_message(
            app->notifications,
            app->verdict == VartaVerdictGenuine ? &sequence_success : &sequence_blink_blue_100);
        if(app->id_read) dolphin_deed(DolphinDeedRfidReadSuccess);
    }

    view_dispatcher_switch_to_view(app->view_dispatcher, VartaAppViewResult);
}

bool varta_app_scene_read_result_on_event(void* context, SceneManagerEvent event) {
    VartaApp* app = context;

    // Back goes past the read rather than into it.
    const bool leaving =
        event.type == SceneManagerEventTypeBack ||
        (event.type == SceneManagerEventTypeCustom && event.event == VartaAppCustomEventExit);

    if(leaving) {
        scene_manager_search_and_switch_to_previous_scene(app->scene_manager, VartaAppSceneStart);
        return true;
    }

    if(event.type != SceneManagerEventTypeCustom) return false;

    if(event.event == VartaAppCustomEventRetry) {
        scene_manager_search_and_switch_to_previous_scene(app->scene_manager, VartaAppSceneRead);
        return true;
    }

    if(event.event == VartaAppCustomEventUse) {
        scene_manager_next_scene(app->scene_manager, VartaAppSceneKeyMenu);
        return true;
    }

    return false;
}

void varta_app_scene_read_result_on_exit(void* context) {
    UNUSED(context);
}
