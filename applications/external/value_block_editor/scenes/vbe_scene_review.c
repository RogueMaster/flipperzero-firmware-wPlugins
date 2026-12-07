#include "../value_block_editor_i.h"

#include <stdio.h>
#include <string.h>

// First queued block the access bits do not allow: fills app->blocked_text.
static bool vbe_review_blocked(VbeApp* app) {
    VbeSession* ses = app->session;
    for(uint8_t blk = 0; blk < VBE_BLOCKS; blk++) {
        if(!((ses->pend_mask >> blk) & 1)) continue;
        int32_t old_v = 0, new_v = 0;
        const bool is_values = vbe_session_value_get_orig(ses, blk, &old_v) &&
                               vbe_session_value_get(ses, blk, &new_v, NULL);
        const VbePlan plan = vbe_plan_block(
            ses->orig,
            blk,
            is_values,
            old_v,
            is_values,
            new_v,
            memcmp(&ses->orig->block[blk].data[12], &ses->pend[blk].data[12], 4) == 0);
        if(plan.method != VbeMethodNo) continue;

        if(blk == 0) {
            snprintf(
                app->blocked_text,
                sizeof(app->blocked_text),
                "S0B0: block 0 is\nread-only.\nUndo or edit it.");
            return true;
        }
        const char* what = !is_values || new_v == old_v ? "change" :
                           new_v > old_v                ? "increase" :
                                                          "decrease";
        snprintf(
            app->blocked_text,
            sizeof(app->blocked_text),
            "S%dB%d: access bits\nforbid this %s.\nUndo or edit it.",
            blk >> 2,
            blk & 3,
            what);
        return true;
    }
    return false;
}

static void vbe_scene_review_callback(void* context, uint32_t id) {
    VbeApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, VbeCustomEventListItem + id);
}

void vbe_scene_review_on_enter(void* context) {
    VbeApp* app = context;
    VbeSession* ses = app->session;

    const uint8_t n = vbe_session_change_count(ses);
    char title[24];
    snprintf(
        title,
        sizeof(title),
        "%s %d change%s",
        ses->mode == VbeModeCard ? "Write" : "Save",
        n,
        n == 1 ? "" : "s");
    vbe_list_reset(app->list, title);

    for(uint8_t blk = 0; blk < VBE_BLOCKS; blk++) {
        if(!((ses->pend_mask >> blk) & 1)) continue;
        char line[28];
        int32_t old_v = 0, new_v = 0;
        const bool is_values = vbe_session_value_get_orig(ses, blk, &old_v) &&
                               vbe_session_value_get(ses, blk, &new_v, NULL);
        VbePlan plan = {VbeMethodNo, MfClassicKeyTypeA, 0};
        if(ses->mode == VbeModeCard) {
            plan = vbe_plan_block(
                ses->orig,
                blk,
                is_values,
                old_v,
                is_values,
                new_v,
                memcmp(&ses->orig->block[blk].data[12], &ses->pend[blk].data[12], 4) == 0);
        }
        if(is_values) {
            snprintf(
                line, sizeof(line), "S%dB%d %ld>%ld", blk >> 2, blk & 3, (long)old_v, (long)new_v);
        } else {
            snprintf(line, sizeof(line), "S%dB%d bytes", blk >> 2, blk & 3);
        }
        vbe_list_add(
            app->list, line, ses->mode == VbeModeCard ? vbe_method_name(plan.method) : "", blk);
    }

    vbe_list_set_footer(app->list, "Back", ses->mode == VbeModeCard ? "Write" : "Save");
    vbe_list_set_callback(app->list, vbe_scene_review_callback, app);
    vbe_switch_view(app, VbeViewList);
}

bool vbe_scene_review_on_event(void* context, SceneManagerEvent event) {
    VbeApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom && event.event >= VbeCustomEventListItem) {
        const uint32_t id = event.event - VbeCustomEventListItem;
        consumed = true;
        if(id == VBE_LIST_ID_FOOTER_LEFT) {
            scene_manager_previous_scene(app->scene_manager);
        } else {
            // OK on a row or the Save / Write button.
            VbeSession* ses = app->session;
            if(ses->mode == VbeModeDump) {
                vbe_dump_output_path(furi_string_get_cstr(ses->file_path), app->out_path);
                scene_manager_next_scene(app->scene_manager, VbeSceneSaveAs);
            } else if(vbe_review_blocked(app)) {
                scene_manager_next_scene(app->scene_manager, VbeSceneNotAllowed);
            } else {
                app->write_done_count = 0;
                scene_manager_next_scene(app->scene_manager, VbeSceneWrite);
            }
        }
    }
    return consumed;
}

void vbe_scene_review_on_exit(void* context) {
    UNUSED(context);
}
