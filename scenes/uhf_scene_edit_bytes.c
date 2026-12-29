#include "../uhf_app_i.h"

// Hex keyboard for one field. It can't be made longer than the field.

static const char* const uhf_scene_edit_bytes_headers[] = {
    [UHFEditPc] = "PC",
    [UHFEditEpc] = "EPC",
    [UHFEditTid] = "TID",
    [UHFEditUser] = "User data",
    [UHFEditRfu] = "RFU bank",
    [UHFEditKillPwd] = "Kill password",
    [UHFEditAccessPwd] = "Access password",
    [UHFEditTidSerial] = "Serial number",
    [UHFEditUsedPwd] = "Access password",
    [UHFEditUsedKillPwd] = "Kill password (not 0)",
};

static void uhf_scene_edit_bytes_callback(void* ctx) {
    UHFApp* uhf_app = ctx;
    view_dispatcher_send_custom_event(uhf_app->view_dispatcher, UHFCustomEventByteInputDone);
}

void uhf_scene_edit_bytes_on_enter(void* ctx) {
    UHFApp* uhf_app = ctx;
    UHFEditor* editor = &uhf_app->editor;
    uint8_t size = uhf_editor_load_bytes(editor, editor->target);
    const char* header = editor->target != UHFEditTidNumber ?
                             uhf_scene_edit_bytes_headers[editor->target] :
                         editor->number_field == UHFTidMdid ? "Maker (001 to 1FF)" :
                                                              "Model (000 to FFF)";
    byte_input_set_header_text(uhf_app->byte_input, header);
    byte_input_set_result_callback(
        uhf_app->byte_input, uhf_scene_edit_bytes_callback, NULL, uhf_app, editor->bytes, size);
    view_dispatcher_switch_to_view(uhf_app->view_dispatcher, UHFViewByteInput);
}

// Use the access password that was entered, and go on with what needed it.
static bool uhf_scene_edit_bytes_use_password(UHFApp* uhf_app) {
    SceneManager* scene_manager = uhf_app->scene_manager;
    uhf_app->worker->access_pwd = uhf_pwd_to_number(uhf_app->editor.used_pwd);
    if(scene_manager_has_previous_scene(scene_manager, UHFSceneWriteTag)) {
        scene_manager_set_scene_state(scene_manager, UHFSceneWriteTag, UHFWriteStepWrite);
    } else if(scene_manager_has_previous_scene(scene_manager, UHFSceneReadTagSuccess)) {
        scene_manager_set_scene_state(scene_manager, UHFSceneReadTag, UHFReadModeUnlock);
        return scene_manager_search_and_switch_to_previous_scene(scene_manager, UHFSceneReadTag);
    }
    return scene_manager_previous_scene(scene_manager);
}

// The PC holds the length of the EPC. If they differ, ask which of them to change. Returns
// false to go on typing.
static bool uhf_scene_edit_bytes_check_pc(UHFApp* uhf_app) {
    UHFEditor* editor = &uhf_app->editor;
    if(editor->target != UHFEditPc) return true;
    uint8_t words = uhf_editor_get_words(editor, EPCBank);
    uint8_t pc_words = uhf_editor_get_pc_words(editor);
    if(words == pc_words) return true;

    char text[96];
    snprintf(
        text,
        sizeof(text),
        "%02X%02X means %u bytes, not %u\nFix: PC becomes %04X\nKeep: EPC becomes %u bytes",
        editor->bytes[0],
        editor->bytes[1],
        pc_words * 2,
        words * 2,
        uhf_editor_get_fixed_pc(editor),
        pc_words * 2);
    DialogMessage* message = dialog_message_alloc();
    dialog_message_set_header(message, "PC Doesn't Fit EPC", 2, 2, AlignLeft, AlignTop);
    dialog_message_set_text(message, text, 2, 14, AlignLeft, AlignTop);
    dialog_message_set_buttons(message, "Keep", NULL, "Fix");
    DialogMessageButton button = dialog_message_show(uhf_app->uhf_device->dialogs, message);
    dialog_message_free(message);
    if(button == DialogMessageButtonRight) uhf_editor_fix_pc(editor);
    return button != DialogMessageButtonBack;
}

bool uhf_scene_edit_bytes_on_event(void* ctx, SceneManagerEvent event) {
    UHFApp* uhf_app = ctx;
    if(event.type != SceneManagerEventTypeCustom || event.event != UHFCustomEventByteInputDone) {
        return false; // Back leaves the field as it was
    }
    if(!uhf_scene_edit_bytes_check_pc(uhf_app)) return true;
    if(uhf_editor_store_bytes(&uhf_app->editor)) {
        if(uhf_app->editor.target == UHFEditUsedPwd) {
            return uhf_scene_edit_bytes_use_password(uhf_app);
        }
        if(uhf_app->editor.target == UHFEditUsedKillPwd) {
            scene_manager_set_scene_state(
                uhf_app->scene_manager, UHFSceneKillTag, UHFKillStepConfirm);
        }
        return scene_manager_previous_scene(uhf_app->scene_manager);
    }
    notification_message(uhf_app->notifications, &sequence_error); // out of range
    return true;
}

void uhf_scene_edit_bytes_on_exit(void* ctx) {
    UHFApp* uhf_app = ctx;
    byte_input_set_result_callback(uhf_app->byte_input, NULL, NULL, NULL, NULL, 0);
    byte_input_set_header_text(uhf_app->byte_input, "");
}
