#include "../value_block_editor_i.h"

#include <stdio.h>

// First block whose write may have gone through without being confirmed: " S1B1 may be written."
static void uncertain_note(const VbeApp* app, char* out, size_t size) {
    out[0] = '\0';
    for(uint8_t i = 0; i < VBE_BLOCKS; i++) {
        if((app->session->uncertain_mask >> i) & 1) {
            snprintf(out, size, "S%dB%d may be written.", i >> 2, i & 3);
            return;
        }
    }
}

// Leaving for the Card screen: tell the user to read again if something is unconfirmed.
static void uncertain_toast(VbeApp* app) {
    if(!app->session->uncertain_mask) return;
    char note[28];
    uncertain_note(app, note, sizeof(note));
    snprintf(app->uncertain_text, sizeof(app->uncertain_text), "%s\nRead card again.", note);
    app->pending_toast = app->uncertain_text;
}

static uint8_t popcount_mask(uint64_t m) {
    uint8_t n = 0;
    for(; m; m &= m - 1) n++;
    return n;
}

void vbe_scene_write_result_on_enter(void* context) {
    VbeApp* app = context;
    const VbeWriteStatus* s = &app->write_status;
    char text[128];

    vbe_sound(
        app,
        app->write_result_event == VbeCustomEventWriterDone ? VbeSoundSuccess : VbeSoundError);

    switch(app->write_result_event) {
    case VbeCustomEventWriterDone: {
        // The Write scene already made the written blocks the new baseline.
        snprintf(
            text,
            sizeof(text),
            "%d block%s written\nand verified.",
            app->write_done_count,
            app->write_done_count == 1 ? "" : "s");
        vbe_show_dialog(app, "Write done", text, NULL, "OK", NULL);
        break;
    }
    case VbeCustomEventWriterWrongCard: {
        char expected[21];
        vbe_uid_to_str(app->session->orig, expected, sizeof(expected));
        if(app->write_done_count == 0) {
            snprintf(
                text, sizeof(text), "Expected %s,\ngot %s.\nNothing written.", expected, s->text);
        } else {
            snprintf(
                text,
                sizeof(text),
                "Expected %s,\ngot %s.\n%d block%s already written.",
                expected,
                s->text,
                app->write_done_count,
                app->write_done_count == 1 ? "" : "s");
        }
        vbe_show_dialog(app, "Different card", text, "Back", NULL, NULL);
        break;
    }
    case VbeCustomEventWriterCardLost:
        {
            char note[28];
            uncertain_note(app, note, sizeof(note));
            snprintf(
                text,
                sizeof(text),
                "%d of %d written.\nTap again to finish.\n%s",
                app->write_done_count,
                app->write_done_count + popcount_mask(app->session->pend_mask),
                note);
        }
        vbe_show_dialog(app, "Card lost", text, "Later", NULL, "Retry");
        break;
    case VbeCustomEventWriterStopped:
        snprintf(
            text,
            sizeof(text),
            "Stopped. %d of %d written.\nThe rest is still queued.",
            app->write_done_count,
            app->write_done_count + popcount_mask(app->session->pend_mask));
        vbe_show_dialog(app, "Write stopped", text, NULL, "OK", NULL);
        break;
    default: {
        char note[28];
        uncertain_note(app, note, sizeof(note));
        snprintf(text, sizeof(text), "%s\n%s", s->text, note);
        vbe_show_dialog(app, "Write failed", text, NULL, "OK", NULL);
        break;
    }
    }
}

bool vbe_scene_write_result_on_event(void* context, SceneManagerEvent event) {
    VbeApp* app = context;
    bool consumed = false;

    const bool back = event.type == SceneManagerEventTypeBack;
    const bool custom = event.type == SceneManagerEventTypeCustom;

    switch(app->write_result_event) {
    case VbeCustomEventWriterDone:
    case VbeCustomEventWriterFailed:
    case VbeCustomEventWriterStopped:
        if(back || (custom && event.event == VbeCustomEventDialogCenter)) {
            uncertain_toast(app);
            consumed = scene_manager_search_and_switch_to_previous_scene(
                app->scene_manager, VbeSceneCard);
        }
        break;
    case VbeCustomEventWriterWrongCard:
        if(back || (custom && event.event == VbeCustomEventDialogLeft)) {
            consumed = scene_manager_search_and_switch_to_previous_scene(
                app->scene_manager, VbeSceneReview);
        }
        break;
    case VbeCustomEventWriterCardLost:
        if(back || (custom && event.event == VbeCustomEventDialogLeft)) {
            uncertain_toast(app);
            consumed = scene_manager_search_and_switch_to_previous_scene(
                app->scene_manager, VbeSceneCard);
        } else if(custom && event.event == VbeCustomEventDialogRight) {
            // Back to the Write scene, which starts again from the first block. Blocks that
            // already hold their target are only counted, so nothing is applied twice.
            consumed = scene_manager_previous_scene(app->scene_manager);
        }
        break;
    }
    return consumed;
}

void vbe_scene_write_result_on_exit(void* context) {
    VbeApp* app = context;
    dialog_ex_reset(app->dialog_ex);
}
