#include "../seader_i.h"
#include "../resource_instrumentation.h"

static void seader_scene_read_uhf_result_widget_callback(
    GuiButtonType result,
    InputType type,
    void* context) {
    Seader* seader = context;
    if(type == InputTypeShort) {
        view_dispatcher_send_custom_event(seader->view_dispatcher, result);
    }
}

static void seader_scene_read_uhf_result_render(Seader* seader, bool notify) {
    Widget* widget = seader_get_widget(seader);
    seader_temp_strings_ensure(seader, 3U);
    FuriString* line1 = seader->temp_strings[0];
    FuriString* line2 = seader->temp_strings[1];
    FuriString* line3 = seader->temp_strings[2];

    widget_reset(widget);
    const bool relock = seader->uhf_read_mode == SeaderUhfReadModeRelock;
    if(relock) {
        furi_string_set(
            line1, seader->uhf_relock_success ? seader_label_relocked : "Relock failed");
    } else if(seader->uhf_result_len == 0U) {
        furi_string_set(line1, "UHF read failed");
    } else {
        furi_string_printf(
            line1, "UHF %s", seader->uhf_result_label[0] ? seader->uhf_result_label : "Data");
    }
    furi_string_reset(line2);
    furi_string_reset(line3);

    // Show 16 bytes per page, eight per line, so the full EPC or TID stays readable.
    const size_t page_count = (seader->uhf_result_len + 15U) / 16U;
    size_t page = scene_manager_get_scene_state(seader->scene_manager, SeaderSceneReadUhfResult);
    if(page_count && page >= page_count) page = 0;
    if(!relock && page_count > 1U) {
        furi_string_cat_printf(line1, " %u/%u", (unsigned)(page + 1U), (unsigned)page_count);
    }
    const size_t start = page * 16U;
    const size_t end = start + 16U < seader->uhf_result_len ? start + 16U : seader->uhf_result_len;
    for(size_t i = start; !relock && i < end; i++) {
        FuriString* target = i - start < 8U ? line2 : line3;
        furi_string_cat_printf(target, "%02X", seader->uhf_result_data[i]);
    }
    if(relock) {
        furi_string_set(
            line2, seader->uhf_relock_success ? "Public mode confirmed" : seader_label_keep_tag);
        if(!seader->uhf_relock_success) {
            if(!seader->read_error[0]) furi_string_set(line3, seader_label_retry_relock);
        } else if(notify) {
            notification_message(seader->notifications, &sequence_success);
        }
        if(!seader->uhf_relock_success && notify)
            notification_message(seader->notifications, &sequence_error);
    } else if(seader->uhf_result_len == 0U) {
        if(!seader->read_error[0]) furi_string_set(line2, seader_label_read_failed);
        if(notify) notification_message(seader->notifications, &sequence_error);
    } else if(notify) {
        notification_message(seader->notifications, &sequence_success);
    }

    widget_add_button_element(
        widget,
        GuiButtonTypeLeft,
        relock ? "Relock" : seader_label_retry,
        seader_scene_read_uhf_result_widget_callback,
        seader);
    widget_add_button_element(
        widget,
        GuiButtonTypeRight,
        seader_label_back,
        seader_scene_read_uhf_result_widget_callback,
        seader);
    if(!relock && page_count > 1U) {
        widget_add_button_element(
            widget,
            GuiButtonTypeCenter,
            "Next",
            seader_scene_read_uhf_result_widget_callback,
            seader);
    }
    widget_add_string_element(
        widget, 64, 10, AlignCenter, AlignCenter, FontPrimary, furi_string_get_cstr(line1));
    if(!furi_string_empty(line2)) {
        widget_add_string_element(
            widget, 64, 26, AlignCenter, AlignCenter, FontSecondary, furi_string_get_cstr(line2));
    }
    if(seader->read_error[0] &&
       (relock ? !seader->uhf_relock_success : seader->uhf_result_len == 0U)) {
        // Preserve the safety cue above while Up/Down reveals the complete error.
        widget_add_text_scroll_element(
            widget, 4, relock ? 34 : 18, 120, relock ? 15 : 31, seader->read_error);
    } else if(!furi_string_empty(line3)) {
        widget_add_string_element(
            widget, 64, 38, AlignCenter, AlignCenter, FontSecondary, furi_string_get_cstr(line3));
    }

    view_dispatcher_switch_to_view(seader->view_dispatcher, SeaderViewWidget);
}

void seader_scene_read_uhf_result_on_enter(void* context) {
    Seader* seader = context;
    if(seader->uhf_read_mode == SeaderUhfReadModeRelock) {
        seader_resource_instrumentation_transition(SeaderResourceCheckpointRelockDone);
    }
    seader_scene_read_uhf_result_render(seader, true);
}

bool seader_scene_read_uhf_result_on_event(void* context, SceneManagerEvent event) {
    Seader* seader = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == GuiButtonTypeLeft) {
            // back to the read scene, which starts the read again
            consumed = scene_manager_previous_scene(seader->scene_manager);
        } else if(event.event == GuiButtonTypeRight) {
            consumed = scene_manager_search_and_switch_to_previous_scene(
                seader->scene_manager, SeaderSceneReadUhfMenu);
        } else if(
            event.event == GuiButtonTypeCenter &&
            seader->uhf_read_mode != SeaderUhfReadModeRelock && seader->uhf_result_len > 16U) {
            size_t page_count = (seader->uhf_result_len + 15U) / 16U;
            size_t page =
                scene_manager_get_scene_state(seader->scene_manager, SeaderSceneReadUhfResult);
            scene_manager_set_scene_state(
                seader->scene_manager, SeaderSceneReadUhfResult, (page + 1U) % page_count);
            seader_scene_read_uhf_result_render(seader, false);
            consumed = true;
        }
    } else if(event.type == SceneManagerEventTypeBack) {
        consumed = scene_manager_search_and_switch_to_previous_scene(
            seader->scene_manager, SeaderSceneReadUhfMenu);
    }

    return consumed;
}

void seader_scene_read_uhf_result_on_exit(void* context) {
    Seader* seader = context;
    if(seader->widget) {
        widget_reset(seader->widget);
    }
    seader_temp_strings_release(seader, 3U);
    scene_manager_set_scene_state(seader->scene_manager, SeaderSceneReadUhfResult, 0U);
}
