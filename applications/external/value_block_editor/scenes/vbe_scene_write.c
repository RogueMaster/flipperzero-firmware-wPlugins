#include "../value_block_editor_i.h"

#include <string.h>

// Runs on the worker thread.
static void
    vbe_scene_write_callback(void* context, VbeWriterEvent event, const VbeWriteStatus* s) {
    VbeApp* app = context;
    uint32_t custom = 0;

    switch(event) {
    case VbeWriterEventCardFound:
        vbe_sound(app, VbeSoundTick);
        custom = VbeCustomEventWriterCardFound;
        break;
    case VbeWriterEventProgress:
        if(s->verifying) vbe_sound(app, VbeSoundTick); // one tick per block written
        vbe_progress_view_set_write(
            app->progress_view, s->index, s->total, s->verifying, s->label);
        return;
    case VbeWriterEventDone:
        custom = VbeCustomEventWriterDone;
        break;
    case VbeWriterEventWrongCard:
        custom = VbeCustomEventWriterWrongCard;
        break;
    case VbeWriterEventCardLost:
        custom = VbeCustomEventWriterCardLost;
        break;
    case VbeWriterEventFailed:
        custom = VbeCustomEventWriterFailed;
        break;
    }
    app->write_status = *s; // the worker stops right after a terminal event
    view_dispatcher_send_custom_event(app->view_dispatcher, custom);
}

void vbe_scene_write_on_enter(void* context) {
    VbeApp* app = context;
    VbeSession* ses = app->session;

    char uid[21];
    vbe_uid_to_str(ses->orig, uid, sizeof(uid));
    vbe_progress_view_set_tap(app->progress_view, uid);
    vbe_switch_view(app, VbeViewProgress);

    app->writer =
        vbe_writer_alloc(ses->orig, ses->pend, ses->pend_mask, vbe_scene_write_callback, app);
    vbe_writer_start(app->writer);
}

bool vbe_scene_write_on_event(void* context, SceneManagerEvent event) {
    VbeApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeBack) {
        // Stop the worker, then let WriteResult say what is on the card. If nothing was written
        // yet this simply goes back to the Review.
        vbe_writer_stop(app->writer);
        if(vbe_writer_done_mask(app->writer) == 0) {
            return scene_manager_previous_scene(app->scene_manager);
        }
        app->write_status = (VbeWriteStatus){0};
        app->write_result_event = VbeCustomEventWriterStopped;
        scene_manager_next_scene(app->scene_manager, VbeSceneWriteResult);
        return true;
    }
    if(event.type != SceneManagerEventTypeCustom) return false;

    switch(event.event) {
    case VbeCustomEventWriterCardFound:
        consumed = true; // the progress view switches itself on the first Progress event
        break;
    case VbeCustomEventWriterDone:
    case VbeCustomEventWriterWrongCard:
    case VbeCustomEventWriterCardLost:
    case VbeCustomEventWriterFailed:
        app->write_result_event = event.event;
        scene_manager_next_scene(app->scene_manager, VbeSceneWriteResult);
        consumed = true;
        break;
    default:
        break;
    }
    return consumed;
}

void vbe_scene_write_on_exit(void* context) {
    VbeApp* app = context;
    if(app->writer) {
        // Whatever the card now holds becomes the new baseline, whatever ended the write.
        vbe_writer_stop(app->writer);
        const uint64_t done = vbe_writer_done_mask(app->writer);
        for(uint64_t m = done; m; m &= m - 1)
            app->write_done_count++;
        vbe_session_commit_mask(app->session, done);

        // Blocks the worker saw but did not finish: the card really holds what it saw, which may
        // differ from `orig` (a failed INC/DEC changes the card without reaching "done").
        const uint64_t seen = vbe_writer_seen_mask(app->writer) & ~done;
        const uint64_t uncertain = vbe_writer_uncertain_mask(app->writer) & ~done;
        for(uint8_t i = 0; i < VBE_BLOCKS; i++) {
            if(((seen & ~uncertain) >> i) & 1) {
                vbe_session_set_card_block(app->session, i, &vbe_writer_seen(app->writer)[i]);
            }
        }
        app->session->uncertain_mask = (app->session->uncertain_mask & ~(seen | done)) | uncertain;
        vbe_writer_free(app->writer);
        app->writer = NULL;
    }
}
