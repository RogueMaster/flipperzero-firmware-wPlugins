#include "value_block_editor_i.h"

#include <stdio.h>

#include <notification/notification_messages_notes.h>

static const NotificationSequence vbe_sequence_tick = {
    &message_note_e6,
    &message_delay_50,
    &message_sound_off,
    NULL,
};

void vbe_sound(VbeApp* app, VbeSound sound) {
    if(!app->settings.sound) return;
    switch(sound) {
    case VbeSoundTick:
        notification_message(app->notifications, &vbe_sequence_tick);
        break;
    case VbeSoundSuccess:
        notification_message(app->notifications, &sequence_success);
        break;
    case VbeSoundError:
        notification_message(app->notifications, &sequence_error);
        break;
    }
}

#define VBE_CLICK_GUARD_MS 200

void vbe_switch_view(VbeApp* app, uint32_t view) {
    app->view_switch_tick = furi_get_tick();
    view_dispatcher_switch_to_view(app->view_dispatcher, view);
}

static bool vbe_custom_event_callback(void* context, uint32_t event) {
    furi_assert(context);
    VbeApp* app = context;

    // Clicks on dialog buttons and list items right after a screen change are most likely a
    // double click meant for the previous screen: they must not confirm the next one.
    const bool is_click = (event >= VbeCustomEventDialogLeft && event <= VbeCustomEventDialogRight) ||
                          event >= VbeCustomEventListItem;
    if(is_click && furi_get_tick() - app->view_switch_tick < VBE_CLICK_GUARD_MS) return true;
    return scene_manager_handle_custom_event(app->scene_manager, event);
}

static bool vbe_back_event_callback(void* context) {
    furi_assert(context);
    VbeApp* app = context;
    return scene_manager_handle_back_event(app->scene_manager);
}

static void vbe_dialog_result_callback(DialogExResult result, void* context) {
    VbeApp* app = context;
    uint32_t event = VbeCustomEventDialogCenter;
    if(result == DialogExResultLeft) event = VbeCustomEventDialogLeft;
    if(result == DialogExResultRight) event = VbeCustomEventDialogRight;
    view_dispatcher_send_custom_event(app->view_dispatcher, event);
}

void vbe_show_dialog(
    VbeApp* app,
    const char* header,
    const char* text,
    const char* left,
    const char* center,
    const char* right) {
    furi_string_set(app->dialog_text, text);
    dialog_ex_set_header(app->dialog_ex, header, 64, 2, AlignCenter, AlignTop);
    dialog_ex_set_text(
        app->dialog_ex, furi_string_get_cstr(app->dialog_text), 64, 14, AlignCenter, AlignTop);
    dialog_ex_set_left_button_text(app->dialog_ex, left);
    dialog_ex_set_center_button_text(app->dialog_ex, center);
    dialog_ex_set_right_button_text(app->dialog_ex, right);
    dialog_ex_set_context(app->dialog_ex, app);
    dialog_ex_set_result_callback(app->dialog_ex, vbe_dialog_result_callback);
    vbe_switch_view(app, VbeViewDialogEx);
}

bool vbe_save_dump(VbeApp* app) {
    MfClassicData* data = mf_classic_alloc();
    vbe_session_build_data(app->session, data);
    bool tmp_kept = false;
    const bool ok = vbe_dump_save(data, furi_string_get_cstr(app->out_path), &tmp_kept);
    mf_classic_free(data);
    if(ok) {
        vbe_session_commit(app->session);
    } else {
        app->error_header = "Cannot save";
        app->error_text = tmp_kept ? "Not replaced. The new\ncopy was kept as\nthe .tmp file." :
                                     "The file could not\nbe written.";
        app->error_back_to = VbeSceneCard;
    }
    return ok;
}

void vbe_open_field(VbeApp* app, const VbeField* field, int8_t layout, uint32_t back_scene) {
    app->edit_field = *field;
    app->edit_layout = layout;

    if(!vbe_session_sector_available(app->session, field->sector)) {
        snprintf(
            app->error_buf,
            sizeof(app->error_buf),
            app->session->mode == VbeModeCard ? "No key for S%d" : "S%d is not in the dump",
            field->sector);
        app->error_header = "Locked";
        app->error_text = app->error_buf;
        app->error_back_to = back_scene;
        scene_manager_next_scene(app->scene_manager, VbeSceneError);
        return;
    }

    app->open_target = VbeSceneField;
    scene_manager_next_scene(
        app->scene_manager, field->sector == 0 ? VbeSceneSectorZeroWarn : VbeSceneField);
}

static VbeApp* vbe_app_alloc(void) {
    VbeApp* app = malloc(sizeof(VbeApp));

    app->view_dispatcher = view_dispatcher_alloc();
    app->scene_manager = scene_manager_alloc(&vbe_scene_handlers, app);
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_custom_event_callback(app->view_dispatcher, vbe_custom_event_callback);
    view_dispatcher_set_navigation_event_callback(app->view_dispatcher, vbe_back_event_callback);

    app->gui = furi_record_open(RECORD_GUI);
    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);

    app->storage = furi_record_open(RECORD_STORAGE);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);
    app->dialogs = furi_record_open(RECORD_DIALOGS);
    app->session = vbe_session_alloc();
    app->dump_path = furi_string_alloc_set(EXT_PATH("nfc"));
    app->dialog_text = furi_string_alloc();
    app->out_path = furi_string_alloc();
    app->layout_count = vbe_layouts_load(app->storage, app->layouts);
    app->edit_layout = -1;
    app->setup_layout = -1;
    app->setup_field = (VbeField){.sector = 1, .block = 0, .offset = 0, .length = 1};
    app->open_target = VbeSceneValue;
    app->pending_toast = NULL;
    app->open_pending = false;
    app->error_back_to = VbeSceneMain;
    app->error_header = "";
    app->error_text = "";

    vbe_settings_init(&app->settings);
    vbe_settings_load(app->storage, &app->settings);

    app->submenu = submenu_alloc();
    view_dispatcher_add_view(app->view_dispatcher, VbeViewSubmenu, submenu_get_view(app->submenu));

    app->variable_item_list = variable_item_list_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher,
        VbeViewVariableItemList,
        variable_item_list_get_view(app->variable_item_list));

    app->widget = widget_alloc();
    view_dispatcher_add_view(app->view_dispatcher, VbeViewWidget, widget_get_view(app->widget));

    app->popup = popup_alloc();
    view_dispatcher_add_view(app->view_dispatcher, VbeViewPopup, popup_get_view(app->popup));

    app->digit_input = vbe_digit_input_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, VbeViewDigitInput, vbe_digit_input_get_view(app->digit_input));

    app->list = vbe_list_alloc();
    view_dispatcher_add_view(app->view_dispatcher, VbeViewList, vbe_list_get_view(app->list));

    app->dialog_ex = dialog_ex_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, VbeViewDialogEx, dialog_ex_get_view(app->dialog_ex));

    app->value_view = vbe_value_view_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, VbeViewValue, vbe_value_view_get_view(app->value_view));

    app->progress_view = vbe_progress_view_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, VbeViewProgress, vbe_progress_view_get_view(app->progress_view));

    app->text_input = text_input_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, VbeViewTextInput, text_input_get_view(app->text_input));

    return app;
}

static void vbe_app_free(VbeApp* app) {
    furi_assert(app);

    vbe_settings_save(app->storage, &app->settings);

    view_dispatcher_remove_view(app->view_dispatcher, VbeViewSubmenu);
    submenu_free(app->submenu);

    view_dispatcher_remove_view(app->view_dispatcher, VbeViewVariableItemList);
    variable_item_list_free(app->variable_item_list);

    view_dispatcher_remove_view(app->view_dispatcher, VbeViewWidget);
    widget_free(app->widget);

    view_dispatcher_remove_view(app->view_dispatcher, VbeViewPopup);
    popup_free(app->popup);

    view_dispatcher_remove_view(app->view_dispatcher, VbeViewDigitInput);
    vbe_digit_input_free(app->digit_input);

    view_dispatcher_remove_view(app->view_dispatcher, VbeViewList);
    vbe_list_free(app->list);

    view_dispatcher_remove_view(app->view_dispatcher, VbeViewDialogEx);
    dialog_ex_free(app->dialog_ex);

    view_dispatcher_remove_view(app->view_dispatcher, VbeViewValue);
    vbe_value_view_free(app->value_view);

    view_dispatcher_remove_view(app->view_dispatcher, VbeViewProgress);
    vbe_progress_view_free(app->progress_view);

    view_dispatcher_remove_view(app->view_dispatcher, VbeViewTextInput);
    text_input_free(app->text_input);

    view_dispatcher_free(app->view_dispatcher);
    scene_manager_free(app->scene_manager);

    vbe_settings_free(&app->settings);

    vbe_keys_free(&app->key_list);
    vbe_session_free(app->session);
    furi_string_free(app->dump_path);
    furi_string_free(app->dialog_text);
    furi_string_free(app->out_path);

    furi_record_close(RECORD_DIALOGS);
    app->dialogs = NULL;

    furi_record_close(RECORD_NOTIFICATION);
    app->notifications = NULL;

    furi_record_close(RECORD_STORAGE);
    app->storage = NULL;

    furi_record_close(RECORD_GUI);
    app->gui = NULL;

    free(app);
}

int32_t value_block_editor_app(void* p) {
    UNUSED(p);

    VbeApp* app = vbe_app_alloc();

    scene_manager_next_scene(app->scene_manager, VbeSceneMain);
    view_dispatcher_run(app->view_dispatcher);

    vbe_app_free(app);
    return 0;
}
