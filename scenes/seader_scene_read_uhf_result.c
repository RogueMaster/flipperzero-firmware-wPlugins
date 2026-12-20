#include "../seader_i.h"
#include "../resource_instrumentation.h"

static void
    seader_uhf_result_error_lines(const char* error, FuriString* first, FuriString* second) {
    if(!error || !error[0]) return;
    char first_line[32];
    size_t first_len = strcspn(error, "\n");
    if(first_len >= sizeof(first_line)) first_len = sizeof(first_line) - 1U;
    memcpy(first_line, error, first_len);
    first_line[first_len] = '\0';
    furi_string_set(first, first_line);
    const char* next = strchr(error, '\n');
    if(next && next[1]) furi_string_set(second, next + 1U);
}

static void seader_scene_read_uhf_result_widget_callback(
    GuiButtonType result,
    InputType type,
    void* context) {
    Seader* seader = context;
    if(type == InputTypeShort) {
        view_dispatcher_send_custom_event(seader->view_dispatcher, result);
    }
}

void seader_scene_read_uhf_result_on_enter(void* context) {
    Seader* seader = context;
    if(seader->uhf_read_mode == SeaderUhfReadModeRelock) {
        seader_resource_instrumentation_transition(SeaderResourceCheckpointRelockDone);
    }
    Widget* widget = seader_get_widget(seader);
    seader_temp_strings_ensure(seader, 3U);
    FuriString* line1 = seader->temp_strings[0];
    FuriString* line2 = seader->temp_strings[1];
    FuriString* line3 = seader->temp_strings[2];

    widget_reset(widget);
    const bool relock = seader->uhf_read_mode == SeaderUhfReadModeRelock;
    if(relock) {
        furi_string_set(
            line1, seader->uhf_relock_success ? seader_label_relocked : "Relock unconfirmed");
    } else {
        furi_string_printf(
            line1, "UHF %s", seader->uhf_result_label[0] ? seader->uhf_result_label : "Data");
    }
    furi_string_reset(line2);
    furi_string_reset(line3);

    // 8 bytes a line: 12 (a whole 96-bit EPC) is wider than the screen
    for(size_t i = 0; !relock && i < seader->uhf_result_len; i++) {
        FuriString* target = i < 8U ? line2 : line3;
        furi_string_cat_printf(target, "%02X", seader->uhf_result_data[i]);
    }
    if(relock) {
        furi_string_set(
            line2, seader->uhf_relock_success ? "Public mode confirmed" : seader_label_keep_tag);
        if(!seader->uhf_relock_success) {
            if(seader->read_error[0]) {
                seader_uhf_result_error_lines(seader->read_error, line2, line3);
                if(furi_string_empty(line3)) furi_string_set(line3, seader_label_keep_tag);
            } else {
                furi_string_set(line3, seader_label_retry_relock);
            }
        } else {
            notification_message(seader->notifications, &sequence_success);
        }
        if(!seader->uhf_relock_success)
            notification_message(seader->notifications, &sequence_error);
    } else if(seader->uhf_result_len == 0U) {
        furi_string_set(line2, seader_label_read_failed);
        seader_uhf_result_error_lines(seader->read_error, line2, line3);
        notification_message(seader->notifications, &sequence_error);
    } else {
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
    widget_add_string_element(
        widget, 64, 10, AlignCenter, AlignCenter, FontPrimary, furi_string_get_cstr(line1));
    widget_add_string_element(
        widget, 64, 26, AlignCenter, AlignCenter, FontSecondary, furi_string_get_cstr(line2));
    if(!furi_string_empty(line3)) {
        widget_add_string_element(
            widget, 64, 38, AlignCenter, AlignCenter, FontSecondary, furi_string_get_cstr(line3));
    }

    view_dispatcher_switch_to_view(seader->view_dispatcher, SeaderViewWidget);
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
}
