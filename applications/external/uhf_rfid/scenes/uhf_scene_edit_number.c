#include "../uhf_app_i.h"

// Decimal keyboard for a numeric field of the TID builder

static void uhf_scene_edit_number_callback(void* ctx, int32_t number) {
    UHFApp* uhf_app = ctx;
    uhf_app->editor.tid.value[uhf_app->editor.number_field] = number;
    view_dispatcher_send_custom_event(uhf_app->view_dispatcher, UHFCustomEventNumberInputDone);
}

void uhf_scene_edit_number_on_enter(void* ctx) {
    UHFApp* uhf_app = ctx;
    UHFTidField field = uhf_app->editor.number_field;
    snprintf(
        uhf_app->text_store,
        sizeof(uhf_app->text_store),
        "%s (0 to %u)",
        uhf_tid_field_label(field) + 2, // without the "- " of the list
        uhf_tid_field_max(field));
    number_input_set_header_text(uhf_app->number_input, uhf_app->text_store);
    number_input_set_result_callback(
        uhf_app->number_input,
        uhf_scene_edit_number_callback,
        uhf_app,
        uhf_app->editor.tid.value[field],
        0,
        uhf_tid_field_max(field));
    view_dispatcher_switch_to_view(uhf_app->view_dispatcher, UHFViewNumberInput);
}

bool uhf_scene_edit_number_on_event(void* ctx, SceneManagerEvent event) {
    UHFApp* uhf_app = ctx;
    if(event.type != SceneManagerEventTypeCustom || event.event != UHFCustomEventNumberInputDone) {
        return false;
    }
    return scene_manager_previous_scene(uhf_app->scene_manager);
}

void uhf_scene_edit_number_on_exit(void* ctx) {
    UNUSED(ctx);
}
