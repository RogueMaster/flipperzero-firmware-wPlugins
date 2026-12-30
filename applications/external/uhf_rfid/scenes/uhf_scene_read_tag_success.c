#include "../uhf_app_i.h"

/*
 *  Monza R6-P        96-bit   (chip from the TID, else "Read Success")
 *  PC 3000  CRC 1A2B
 *  ─────────────────────────
 *  E280 1160 6000 0209     ▲  (Up/Down scrolls long EPCs)
 *  1234 5678               ▼
 *  ◀ Retry    Save    More ▶   (Unlock instead of Retry if a bank needs a password)
 */

void uhf_scene_read_card_success_widget_callback(GuiButtonType result, InputType type, void* ctx) {
    furi_assert(ctx);
    UHFApp* uhf_app = ctx;

    if(type == InputTypeShort) {
        view_dispatcher_send_custom_event(uhf_app->view_dispatcher, result);
    }
}

void uhf_scene_read_tag_success_on_enter(void* ctx) {
    UHFApp* uhf_app = ctx;
    UHFTag* uhf_tag = uhf_app->worker->uhf_tag_wrapper->uhf_tag;
    Widget* widget = uhf_app->widget;
    FuriString* temp_str = furi_string_alloc();

    UHFTagChip chip;
    const char* title = uhf_tag_get_chip(uhf_tag, &chip) ? uhf_tag_chip_short_name(&chip) : NULL;
    // nothing but the EPC got through; Retry may do better
    if(!uhf_tag_get_tid_size(uhf_tag) && !uhf_tag_get_user_size(uhf_tag) &&
       !uhf_tag_get_rfu_size(uhf_tag)) {
        title = "EPC Only";
    }
    widget_add_string_element(
        widget, 2, 1, AlignLeft, AlignTop, FontPrimary, title ? title : "Read Success");
    furi_string_printf(temp_str, "%u-bit", (unsigned)(uhf_tag_get_epc_size(uhf_tag) * 8));
    widget_add_string_element(
        widget, 126, 2, AlignRight, AlignTop, FontSecondary, furi_string_get_cstr(temp_str));

    uhf_widget_add_pc_crc(widget, 13, uhf_tag);
    widget_add_line_element(widget, 0, 23, 127, 23);

    furi_string_reset(temp_str);
    uhf_format_hex_words(temp_str, uhf_tag_get_epc(uhf_tag), uhf_tag_get_epc_size(uhf_tag));
    widget_add_text_scroll_element(
        widget, UHF_HEX_SCROLL_X, 26, UHF_HEX_SCROLL_WIDTH, 22, furi_string_get_cstr(temp_str));

    widget_add_button_element(
        widget,
        GuiButtonTypeLeft,
        uhf_app->worker->tag_locked ? "Unlock" : "Retry",
        uhf_scene_read_card_success_widget_callback,
        uhf_app);
    widget_add_button_element(
        widget, GuiButtonTypeCenter, "Save", uhf_scene_read_card_success_widget_callback, uhf_app);
    widget_add_button_element(
        widget, GuiButtonTypeRight, "More", uhf_scene_read_card_success_widget_callback, uhf_app);

    view_dispatcher_switch_to_view(uhf_app->view_dispatcher, UHFViewWidget);
    furi_string_free(temp_str);
}

bool uhf_scene_read_tag_success_on_event(void* ctx, SceneManagerEvent event) {
    UHFApp* uhf_app = ctx;
    bool consumed = false;
    if(event.type == SceneManagerEventTypeBack) {
        // back to the multi-read list if the tag was picked from one
        consumed = scene_manager_search_and_switch_to_previous_scene(
            uhf_app->scene_manager,
            scene_manager_has_previous_scene(uhf_app->scene_manager, UHFSceneReadMultiple) ?
                UHFSceneReadMultiple :
                UHFSceneStart);
    } else if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == GuiButtonTypeLeft && uhf_app->worker->tag_locked) {
            uhf_worker_set_target(
                uhf_app->worker,
                uhf_tag_get_epc_id(uhf_app->worker->uhf_tag_wrapper->uhf_tag),
                false);
            uhf_app->editor.target = UHFEditUsedPwd;
            scene_manager_next_scene(uhf_app->scene_manager, UHFSceneEditBytes);
            consumed = true;
        } else if(event.event == GuiButtonTypeLeft) {
            // back to the read scene, which starts detecting again
            consumed = scene_manager_previous_scene(uhf_app->scene_manager);
        } else if(event.event == GuiButtonTypeCenter) {
            scene_manager_set_scene_state(
                uhf_app->scene_manager, UHFSceneSaveName, UHFSaveModeTag);
            scene_manager_next_scene(uhf_app->scene_manager, UHFSceneSaveName);
            consumed = true;
        } else if(event.event == GuiButtonTypeRight) {
            scene_manager_next_scene(uhf_app->scene_manager, UHFSceneTagMenu);
            consumed = true;
        }
    }
    return consumed;
}

void uhf_scene_read_tag_success_on_exit(void* ctx) {
    UHFApp* uhf_app = ctx;
    widget_reset(uhf_app->widget);
}
