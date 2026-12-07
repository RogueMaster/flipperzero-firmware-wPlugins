#include "../value_block_editor_i.h"

#include <stdio.h>
#include <string.h>
#include <toolbox/path.h>

// Runs on the poller thread.
static void vbe_scene_read_card_reader_callback(
    void* context,
    VbeReaderEvent event,
    const VbeReadProgress* p) {
    VbeApp* app = context;

    switch(event) {
    case VbeReaderEventCardDetected:
        vbe_sound(app, VbeSoundTick);
        break;
    case VbeReaderEventProgress:
        vbe_progress_view_set_progress(app->progress_view, p->uid, p->sector, p->keys_found);
        break;
    case VbeReaderEventDone:
        view_dispatcher_send_custom_event(app->view_dispatcher, VbeCustomEventReaderDone);
        break;
    case VbeReaderEventFailed:
        view_dispatcher_send_custom_event(app->view_dispatcher, VbeCustomEventReaderFailed);
        break;
    case VbeReaderEventCardLost:
        view_dispatcher_send_custom_event(app->view_dispatcher, VbeCustomEventReaderCardLost);
        break;
    case VbeReaderEventWrongType:
        view_dispatcher_send_custom_event(app->view_dispatcher, VbeCustomEventReaderWrongType);
        break;
    default:
        break;
    }
}

void vbe_scene_read_card_on_enter(void* context) {
    VbeApp* app = context;

    // The list chosen in the file browser is reused; it is only loaded here the first time
    // (key file remembered from an earlier run).
    VbeKeysResult kr = VbeKeysOk;
    if(app->key_list.count == 0) {
        vbe_keys_free(&app->key_list);
        kr = vbe_keys_load(furi_string_get_cstr(app->settings.key_file), &app->key_list);
    }
    if(kr != VbeKeysOk) {
        // The file is gone, too big or no longer has keys.
        vbe_keys_free(&app->key_list);
        app->error_header = "Cannot use file";
        app->error_text = kr == VbeKeysTooBig ? "File too big." : "No usable keys\nin this file.";
        app->error_back_to = VbeSceneReadMenu;
        view_dispatcher_send_custom_event(app->view_dispatcher, VbeCustomEventReaderFailed);
        return;
    }

    FuriString* name = furi_string_alloc();
    path_extract_filename(app->settings.key_file, name, false);
    vbe_progress_view_reset(app->progress_view, furi_string_get_cstr(name));
    furi_string_free(name);
    vbe_switch_view(app, VbeViewProgress);

    app->reader = vbe_reader_alloc(
        app->key_list.keys, app->key_list.count, vbe_scene_read_card_reader_callback, app);
    vbe_reader_start(app->reader);
}

bool vbe_scene_read_card_on_event(void* context, SceneManagerEvent event) {
    VbeApp* app = context;
    bool consumed = false;

    if(event.type != SceneManagerEventTypeCustom) return false;

    switch(event.event) {
    case VbeCustomEventReaderDone: {
        vbe_sound(app, VbeSoundSuccess);
        const MfClassicData* data = vbe_reader_get_data(app->reader);
        vbe_session_set_data(app->session, data, VbeModeCard);
        furi_string_reset(app->session->file_path);

        // Keys taken from a dump of another card: use them, but say so.
        size_t len = 0;
        const uint8_t* uid = mf_classic_get_uid(data, &len);
        app->keys_from_other_card =
            app->key_list.from_dump &&
            (app->key_list.dump_uid_len != len || memcmp(app->key_list.dump_uid, uid, len) != 0);
        if(app->keys_from_other_card) {
            size_t n = 0;
            app->dump_uid_str[0] = '\0';
            for(uint8_t i = 0; i < app->key_list.dump_uid_len && n + 2 < sizeof(app->dump_uid_str);
                i++) {
                n += snprintf(
                    app->dump_uid_str + n,
                    sizeof(app->dump_uid_str) - n,
                    "%02X",
                    app->key_list.dump_uid[i]);
            }
        }

        scene_manager_next_scene(
            app->scene_manager,
            app->keys_from_other_card ? VbeSceneOtherUidWarn : VbeSceneReadDone);
        consumed = true;
        break;
    }
    case VbeCustomEventReaderWrongType:
        vbe_sound(app, VbeSoundError);
        app->error_header = "Cannot read";
        app->error_text = "Only 1K cards\nare supported.";
        app->error_back_to = VbeSceneReadMenu;
        scene_manager_next_scene(app->scene_manager, VbeSceneError);
        consumed = true;
        break;
    case VbeCustomEventReaderCardLost:
        vbe_sound(app, VbeSoundError);
        app->error_header = "Card lost";
        app->error_text = "Hold the card still\nand read again.";
        app->error_back_to = VbeSceneReadMenu;
        scene_manager_next_scene(app->scene_manager, VbeSceneError);
        consumed = true;
        break;
    case VbeCustomEventReaderFailed:
        vbe_sound(app, VbeSoundError);
        if(!app->reader) {
            // Key file problem, error text already set.
        } else {
            app->error_header = "Read failed";
            app->error_text = "Try again.";
            app->error_back_to = VbeSceneReadMenu;
        }
        scene_manager_next_scene(app->scene_manager, VbeSceneError);
        consumed = true;
        break;
    default:
        break;
    }
    return consumed;
}

void vbe_scene_read_card_on_exit(void* context) {
    VbeApp* app = context;
    if(app->reader) {
        vbe_reader_free(app->reader);
        app->reader = NULL;
    }
    // key_list stays cached for the next read; the reader that points into it is gone.
}
