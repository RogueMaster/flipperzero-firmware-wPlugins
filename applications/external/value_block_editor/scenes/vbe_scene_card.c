#include "../value_block_editor_i.h"

#include <stdio.h>
#include <storage/storage.h>
#include <toolbox/path.h>

// List item ids. Value blocks use their block number (0..62).
#define ID_NO_VALUE_BLOCKS 100
#define ID_LOCKED          101
#define ID_SAVE            102
#define ID_DISCARD         103
#define ID_ADVANCED        104

static void vbe_scene_card_list_callback(void* context, uint32_t id) {
    VbeApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, VbeCustomEventListItem + id);
}

void vbe_scene_card_on_enter(void* context) {
    VbeApp* app = context;
    VbeSession* ses = app->session;

    // Title: file name (dump) or card UID (card mode, phase 5).
    FuriString* title = furi_string_alloc();
    if(ses->mode == VbeModeCard) {
        char uid[21];
        vbe_uid_to_str(ses->orig, uid, sizeof(uid));
        furi_string_printf(title, "Card %s", uid);
    } else {
        path_extract_filename(ses->file_path, title, false);
    }
    vbe_list_reset(app->list, furi_string_get_cstr(title));
    furi_string_free(title);

    char left[28];
    char right[16];

    uint8_t blocks[VBE_VALUE_BLOCKS_MAX];
    const uint8_t n = vbe_session_list_value_blocks(ses, blocks);

    if(n == 0) {
        vbe_list_add(app->list, "No value blocks", "", ID_NO_VALUE_BLOCKS);
    }
    for(uint8_t i = 0; i < n; i++) {
        const uint8_t blk = blocks[i];
        int32_t value;
        uint8_t addr;
        const bool edited = (ses->pend_mask >> blk) & 1;
        const bool unsure = (ses->uncertain_mask >> blk) & 1; // write attempted, not confirmed

        snprintf(left, sizeof(left), "S%d B%d", blk >> 2, blk & 3);
        if(mf_classic_block_to_value(&ses->pend[blk], &value, &addr)) {
            snprintf(
                right, sizeof(right), "%ld%s", (long)value, unsure ? "?" : edited ? "*" : "");
        } else {
            snprintf(right, sizeof(right), "raw%s", unsure ? "?" : edited ? "*" : "");
        }
        vbe_list_add(app->list, left, right, blk);
    }

    // Sectors that are not in the file.
    char locked[64];
    size_t len = 0;
    uint8_t locked_count = 0;
    for(uint8_t s = 0; s < VBE_SECTORS; s++) {
        if(vbe_session_sector_available(ses, s)) continue;
        locked_count++;
        const int w = snprintf(locked + len, sizeof(locked) - len, " S%d", s);
        if(w > 0 && len + (size_t)w < sizeof(locked)) len += w;
    }
    if(locked_count) {
        char label[96];
        snprintf(
            label,
            sizeof(label),
            "%s:%s",
            ses->mode == VbeModeCard ? "No key" : "Not in dump",
            locked);
        vbe_list_add(app->list, label, "", ID_LOCKED);
    }

    vbe_list_add(app->list, "Advanced", "", ID_ADVANCED);

    const uint8_t changes = vbe_session_change_count(ses);
    char count[8] = "";
    if(changes) snprintf(count, sizeof(count), "(%d)", changes);
    vbe_list_add(
        app->list, ses->mode == VbeModeCard ? "Write to card" : "Save dump", count, ID_SAVE);
    if(changes) vbe_list_add(app->list, "Discard changes", "", ID_DISCARD);

    vbe_list_set_callback(app->list, vbe_scene_card_list_callback, app);
    vbe_list_set_selected(app->list, scene_manager_get_scene_state(app->scene_manager, VbeSceneCard));

    vbe_switch_view(app, VbeViewList);

    if(app->pending_toast) {
        vbe_list_show_toast(app->list, app->pending_toast);
        app->pending_toast = NULL;
    }
    if(app->open_pending) {
        view_dispatcher_send_custom_event(app->view_dispatcher, VbeCustomEventOpenPending);
    }
}

bool vbe_scene_card_on_event(void* context, SceneManagerEvent event) {
    VbeApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom && event.event >= VbeCustomEventListItem) {
        const uint32_t id = event.event - VbeCustomEventListItem;
        scene_manager_set_scene_state(
            app->scene_manager, VbeSceneCard, vbe_list_get_selected(app->list));
        consumed = true;

        if(id == ID_NO_VALUE_BLOCKS) {
            vbe_list_show_toast(app->list, "None found. Try Advanced.");
        } else if(id == ID_LOCKED) {
            vbe_list_show_toast(
                app->list,
                app->session->mode == VbeModeCard ? "Key not in your key file. Not editable." :
                                                    "Sector missing from file");
        } else if(id == ID_ADVANCED) {
            app->standalone = false;
            scene_manager_next_scene(app->scene_manager, VbeSceneAdvanced);
        } else if(id == ID_SAVE) {
            if(vbe_session_change_count(app->session)) {
                scene_manager_next_scene(app->scene_manager, VbeSceneReview);
            } else {
                vbe_list_show_toast(app->list, "No changes yet");
            }
        } else if(id == ID_DISCARD) {
            scene_manager_next_scene(app->scene_manager, VbeSceneDiscardConfirm);
        } else {
            app->edit_block = (uint8_t)id;
            app->open_target = VbeSceneValue;
            if((id >> 2) == 0) {
                scene_manager_next_scene(app->scene_manager, VbeSceneSectorZeroWarn);
            } else {
                scene_manager_next_scene(app->scene_manager, VbeSceneValue);
            }
        }
    } else if(event.type == SceneManagerEventTypeCustom && event.event == VbeCustomEventOpenPending) {
        // Sector 0 warning accepted: open the block now.
        app->open_pending = false;
        scene_manager_next_scene(app->scene_manager, app->open_target);
        consumed = true;
    } else if(event.type == SceneManagerEventTypeBack) {
        if(vbe_session_change_count(app->session)) {
            scene_manager_next_scene(app->scene_manager, VbeSceneLeaveConfirm);
            consumed = true;
        } else {
            consumed = scene_manager_search_and_switch_to_previous_scene(
                app->scene_manager, VbeSceneMain);
        }
    }

    return consumed;
}

void vbe_scene_card_on_exit(void* context) {
    UNUSED(context);
}
