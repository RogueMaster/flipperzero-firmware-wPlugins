#include "../uhf_app_i.h"

/*
 *  Write Success
 *  Wrote: EPC + User
 *  ─────────────────────────
 *  E280 1160 6000 0209     (EPC that was written)
 *  1234 5678
 *  ◀ Again              Done ▶
 */

void uhf_scene_write_tag_success_widget_callback(GuiButtonType result, InputType type, void* ctx) {
    furi_assert(ctx);
    UHFApp* uhf_app = ctx;

    if(type == InputTypeShort) {
        view_dispatcher_send_custom_event(uhf_app->view_dispatcher, result);
    }
}

static void uhf_scene_write_tag_success_format_banks(
    FuriString* out,
    M100Module* module,
    UHFTag* uhf_tag) {
    const struct {
        WriteMask mask;
        const char* name;
    } banks[] = {
        {WRITE_EPC, "EPC"}, {WRITE_TID, "TID"}, {WRITE_USER, "User"}, {WRITE_RFU, "RFU"}};
    furi_string_set(out, "Wrote:");
    bool first = true;
    for(size_t i = 0; i < COUNT_OF(banks); i++) {
        if(!m100_is_write_mask_enabled(module, banks[i].mask)) continue;
        // RFU is only written when the source tag's passwords were read
        if(banks[i].mask == WRITE_RFU && uhf_tag_get_rfu_size(uhf_tag) < 2 * UHF_PASSWORD_BYTES)
            continue;
        furi_string_cat_printf(out, first ? " %s" : " + %s", banks[i].name);
        first = false;
    }
    if(first) furi_string_cat_str(out, " nothing (see Settings)");
}

void uhf_scene_write_tag_success_on_enter(void* ctx) {
    UHFApp* uhf_app = ctx;
    UHFTag* uhf_tag = uhf_app->worker->uhf_tag_wrapper->uhf_tag;
    Widget* widget = uhf_app->widget;
    FuriString* temp_str = furi_string_alloc();

    widget_add_string_element(widget, 2, 1, AlignLeft, AlignTop, FontPrimary, "Write Success");
    uhf_scene_write_tag_success_format_banks(temp_str, uhf_app->worker->module, uhf_tag);
    widget_add_string_element(
        widget, 2, 13, AlignLeft, AlignTop, FontSecondary, furi_string_get_cstr(temp_str));
    widget_add_line_element(widget, 0, 23, 127, 23);

    if(m100_is_write_mask_enabled(uhf_app->worker->module, WRITE_EPC)) {
        furi_string_reset(temp_str);
        uhf_format_hex_words(temp_str, uhf_tag_get_epc(uhf_tag), uhf_tag_get_epc_size(uhf_tag));
        widget_add_text_scroll_element(
            widget, UHF_HEX_SCROLL_X, 26, UHF_HEX_SCROLL_WIDTH, 22, furi_string_get_cstr(temp_str));
    }

    widget_add_button_element(
        widget, GuiButtonTypeLeft, "Again", uhf_scene_write_tag_success_widget_callback, uhf_app);
    widget_add_button_element(
        widget, GuiButtonTypeRight, "Done", uhf_scene_write_tag_success_widget_callback, uhf_app);
    view_dispatcher_switch_to_view(uhf_app->view_dispatcher, UHFViewWidget);
    furi_string_free(temp_str);
}

static bool uhf_scene_write_tag_success_done(UHFApp* uhf_app) {
    // return to whichever menu started the write
    const uint32_t targets[] = {UHFSceneSavedMenu, UHFSceneTagMenu, UHFSceneStart};
    for(size_t i = 0; i < COUNT_OF(targets); i++) {
        if(scene_manager_has_previous_scene(uhf_app->scene_manager, targets[i])) {
            return scene_manager_search_and_switch_to_previous_scene(
                uhf_app->scene_manager, targets[i]);
        }
    }
    return false;
}

bool uhf_scene_write_tag_success_on_event(void* ctx, SceneManagerEvent event) {
    UHFApp* uhf_app = ctx;
    bool consumed = false;
    if(event.type == SceneManagerEventTypeBack) {
        consumed = uhf_scene_write_tag_success_done(uhf_app);
    } else if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == GuiButtonTypeLeft) {
            // back to the write scene, which writes the next tag
            consumed = scene_manager_previous_scene(uhf_app->scene_manager);
        } else if(event.event == GuiButtonTypeRight) {
            consumed = uhf_scene_write_tag_success_done(uhf_app);
        }
    }
    return consumed;
}

void uhf_scene_write_tag_success_on_exit(void* ctx) {
    UHFApp* uhf_app = ctx;
    widget_reset(uhf_app->widget);
}
