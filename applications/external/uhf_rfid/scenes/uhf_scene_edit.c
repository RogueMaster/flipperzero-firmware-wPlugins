#include "../uhf_app_i.h"

/*
 *  Edit a tag, or make a new one
 *  EPC            ..F5E7    OK edits a value
 *  EPC Length   < 12 B >    Left/Right sets a length
 *  TID Chip      UCODE 9    takes the TID apart into the fields of the standard
 *  TID            ..F5E7
 *  ...
 *  Done                     Back asks whether to keep the edits, too
 */

typedef enum {
    UHFEditRowEpc,
    UHFEditRowEpcLength,
    UHFEditRowChip,
    UHFEditRowTid,
    UHFEditRowTidLength,
    UHFEditRowUser,
    UHFEditRowUserLength,
    UHFEditRowKillPwd,
    UHFEditRowAccessPwd,
    // rarely needed
    UHFEditRowPc,
    UHFEditRowCrc,
    UHFEditRowRfu,
    UHFEditRowRfuLength,
    UHFEditRowDone,
} UHFEditRow;

static void uhf_scene_edit_enter_callback(void* ctx, uint32_t index) {
    UHFApp* uhf_app = ctx;
    view_dispatcher_send_custom_event(uhf_app->view_dispatcher, index);
}

static bool uhf_scene_edit_is_file(UHFApp* uhf_app) {
    return scene_manager_has_previous_scene(uhf_app->scene_manager, UHFSceneSavedMenu);
}

static bool uhf_scene_edit_is_new(UHFApp* uhf_app) {
    return !uhf_scene_edit_is_file(uhf_app) &&
           !scene_manager_has_previous_scene(uhf_app->scene_manager, UHFSceneReadTagSuccess);
}

static uint8_t uhf_scene_edit_get_changes(UHFApp* uhf_app) {
    return uhf_editor_get_changes(&uhf_app->editor, uhf_app->uhf_device->uhf_tag_wrapper->uhf_tag);
}

// Rows

static void uhf_scene_edit_show_length(VariableItem* item, UHFEditor* editor, BankType bank) {
    char text[8];
    uint8_t words = uhf_editor_get_words(editor, bank);
    uint8_t min_words = uhf_editor_min_words(bank);
    snprintf(text, sizeof(text), "%u B", words * 2);
    // empty comes first, then the allowed lengths
    variable_item_set_current_value_index(
        item, words && min_words ? words - min_words + 1 : words);
    variable_item_set_current_value_text(item, text);
}

static void uhf_scene_edit_length_changed(VariableItem* item) {
    UHFApp* uhf_app = variable_item_get_context(item);
    UHFEditor* editor = &uhf_app->editor;
    uint8_t selected = variable_item_list_get_selected_item_index(uhf_app->variable_item_list);
    uint8_t row = editor->rows[selected];
    BankType bank = row == UHFEditRowEpcLength  ? EPCBank :
                    row == UHFEditRowTidLength  ? TIDBank :
                    row == UHFEditRowUserLength ? UserBank :
                                                  RFUBank;
    uint8_t index = variable_item_get_current_value_index(item);
    uint8_t min_words = uhf_editor_min_words(bank);
    uhf_editor_set_words(editor, bank, index && min_words ? index + min_words - 1 : index);
    uhf_scene_edit_show_length(item, editor, bank);
    // other rows show the end of the bank, or what follows from it
    view_dispatcher_send_custom_event(uhf_app->view_dispatcher, UHFCustomEventEditRowsChanged);
}

static VariableItem*
    uhf_scene_edit_add_row(UHFApp* uhf_app, uint8_t row, const char* label, const char* value) {
    UHFEditor* editor = &uhf_app->editor;
    VariableItem* item =
        variable_item_list_add(uhf_app->variable_item_list, label, 1, NULL, uhf_app);
    if(value) variable_item_set_current_value_text(item, value);
    editor->rows[editor->row_count++] = row;
    return item;
}

static void
    uhf_scene_edit_add_word(UHFApp* uhf_app, uint8_t row, const char* label, uint16_t value) {
    char text[5];
    snprintf(text, sizeof(text), "%04X", value);
    uhf_scene_edit_add_row(uhf_app, row, label, text);
}

static void uhf_scene_edit_add_password(
    UHFApp* uhf_app,
    uint8_t row,
    const char* label,
    const uint8_t* password) {
    char text[9] = "none";
    if(password) snprintf(text, sizeof(text), "%08lX", uhf_pwd_to_number(password));
    uhf_scene_edit_add_row(uhf_app, row, label, text);
}

// A bank's value, and below it its length. An empty one gets a length when it is opened.
static void uhf_scene_edit_add_bank(
    UHFApp* uhf_app,
    uint8_t row,
    const char* label,
    const char* length_label,
    BankType bank) {
    UHFEditor* editor = &uhf_app->editor;
    const uint8_t* data = bank == EPCBank ? editor->tag.epc.data :
                                            uhf_tag_get_bank(&editor->tag, bank)->data;
    uint8_t size = uhf_editor_get_words(editor, bank) * 2;
    // the last bytes are the ones that differ between tags
    char text[8] = "none";
    if(size) {
        snprintf(
            text,
            sizeof(text),
            size > 2 ? "..%02X%02X" : "%02X%02X",
            data[size - 2],
            data[size - 1]);
    }
    uhf_scene_edit_add_row(uhf_app, row, label, text);
    if(!size) return;

    uint8_t min_words = uhf_editor_min_words(bank);
    uint8_t count = uhf_editor_max_words(bank) + 1;
    if(min_words) count -= min_words - 1;
    VariableItem* item = variable_item_list_add(
        uhf_app->variable_item_list, length_label, count, uhf_scene_edit_length_changed, uhf_app);
    uhf_scene_edit_show_length(item, editor, bank);
    editor->rows[editor->row_count++] = row + 1;
}

static void uhf_scene_edit_build_list(UHFApp* uhf_app, uint8_t selected) {
    UHFEditor* editor = &uhf_app->editor;
    UHFTag* tag = &editor->tag;
    UHFTagChip chip;
    const char* name = uhf_tag_get_chip(tag, &chip) ? uhf_tag_chip_short_name(&chip) : NULL;

    uhf_reset_variable_item_list(uhf_app);
    editor->row_count = 0;
    uhf_scene_edit_add_bank(uhf_app, UHFEditRowEpc, "EPC", "EPC Length", EPCBank);
    uhf_scene_edit_add_row(
        uhf_app,
        UHFEditRowChip,
        "TID Chip",
        name          ? name :
        tag->tid.size ? "Unknown" :
                        "Choose");
    uhf_scene_edit_add_bank(uhf_app, UHFEditRowTid, "TID", "TID Length", TIDBank);
    uhf_scene_edit_add_bank(uhf_app, UHFEditRowUser, "User Data", "User Length", UserBank);
    uhf_scene_edit_add_password(uhf_app, UHFEditRowKillPwd, "Kill Pwd", uhf_tag_get_kill_pwd(tag));
    uhf_scene_edit_add_password(
        uhf_app, UHFEditRowAccessPwd, "Access Pwd", uhf_tag_get_access_pwd(tag));
    uhf_scene_edit_add_word(uhf_app, UHFEditRowPc, "PC", uhf_tag_get_epc_pc(tag));
    uhf_scene_edit_add_word(uhf_app, UHFEditRowCrc, "CRC (auto)", uhf_tag_get_epc_crc(tag));
    uhf_scene_edit_add_bank(uhf_app, UHFEditRowRfu, "RFU Bank", "RFU Length", RFUBank);
    uhf_scene_edit_add_row(uhf_app, UHFEditRowDone, "Done", NULL);

    variable_item_list_set_enter_callback(
        uhf_app->variable_item_list, uhf_scene_edit_enter_callback, uhf_app);
    // rows above may have come or gone, so go by what the row is for
    for(uint8_t i = 0; i < editor->row_count; i++) {
        if(editor->rows[i] <= selected) {
            variable_item_list_set_selected_item(uhf_app->variable_item_list, i);
        }
    }
}

void uhf_scene_edit_on_enter(void* ctx) {
    UHFApp* uhf_app = ctx;
    uhf_editor_undo_fill(&uhf_app->editor); // the keyboard was left without entering anything
    uhf_scene_edit_build_list(
        uhf_app, scene_manager_get_scene_state(uhf_app->scene_manager, UHFSceneEdit));
    view_dispatcher_switch_to_view(uhf_app->view_dispatcher, UHFViewVariableItemList);
}

// Keep the edits: in the file, or in the tag that was read or made
static bool uhf_scene_edit_done(UHFApp* uhf_app) {
    UHFTag* tag = &uhf_app->editor.tag;
    bool is_file = uhf_scene_edit_is_file(uhf_app);
    bool is_new = uhf_scene_edit_is_new(uhf_app);
    uint8_t changes = uhf_scene_edit_get_changes(uhf_app);
    if(!is_new && !changes) return scene_manager_previous_scene(uhf_app->scene_manager);
    // stay here if the file can't be written; the error was shown already
    if(is_file && !uhf_device_update_file(uhf_app->uhf_device, tag)) return true;

    uhf_app->worker->tag_locked = false; // Unlock is for the tag as it was read
    UHFTag* edited = uhf_tag_alloc();
    *edited = *tag;
    edited->edited |= changes;
    if(changes & WRITE_USER) edited->user_unread = false; // now it is what the user made it
    uhf_tag_wrapper_set_tag(uhf_app->uhf_device->uhf_tag_wrapper, edited);
    if(is_file) {
        scene_manager_next_scene(uhf_app->scene_manager, UHFSceneSaveSuccess);
        return true;
    }
    // show the edited tag, from where it can be saved or written
    notification_message(uhf_app->notifications, &sequence_success);
    if(is_new) {
        if(changes) uhf_app->new_tag_unsaved = true;
        if(!scene_manager_search_and_switch_to_previous_scene(
               uhf_app->scene_manager, UHFSceneTagMenu)) {
            scene_manager_next_scene(uhf_app->scene_manager, UHFSceneTagMenu);
        }
        return true;
    }
    return scene_manager_search_and_switch_to_previous_scene(
        uhf_app->scene_manager, UHFSceneReadTagSuccess);
}

static bool uhf_scene_edit_back(UHFApp* uhf_app) {
    bool unsaved = uhf_scene_edit_is_new(uhf_app) && uhf_app->new_tag_unsaved;
    if(!uhf_scene_edit_get_changes(uhf_app) && !unsaved) return false;
    DialogMessageButton button = uhf_ask(uhf_app, "Keep\nEdits?", "Discard", "Keep");
    if(button == DialogMessageButtonRight) return uhf_scene_edit_done(uhf_app);
    if(button != DialogMessageButtonLeft) return true; // Back again: go on editing
    // Back can lead to the editor that a new tag was made with
    uhf_editor_begin(&uhf_app->editor, uhf_app->uhf_device->uhf_tag_wrapper->uhf_tag);
    return false;
}

static bool uhf_scene_edit_open_bytes(UHFApp* uhf_app, UHFEditTarget target) {
    if(target == UHFEditAccessPwd && !uhf_tag_get_kill_pwd(&uhf_app->editor.tag) &&
       !uhf_scene_edit_is_new(uhf_app)) {
        // they are written together, and a made-up one would replace the tag's
        uhf_show_message(uhf_app, &I_WarningDolphinFlip_45x42, "Set Kill Pwd\nFirst", NULL, NULL);
        return true;
    }
    uhf_editor_fill_empty(&uhf_app->editor, target);
    scene_manager_next_scene(uhf_app->scene_manager, UHFSceneEditBytes);
    return true;
}

bool uhf_scene_edit_on_event(void* ctx, SceneManagerEvent event) {
    UHFApp* uhf_app = ctx;
    UHFEditor* editor = &uhf_app->editor;
    if(event.type == SceneManagerEventTypeBack) return uhf_scene_edit_back(uhf_app);
    if(event.type != SceneManagerEventTypeCustom) return false;
    if(event.event == UHFCustomEventEditRowsChanged) {
        uint8_t index = variable_item_list_get_selected_item_index(uhf_app->variable_item_list);
        uhf_scene_edit_build_list(uhf_app, editor->rows[index]);
        return true;
    }
    if(event.event >= editor->row_count) return false;

    uint8_t row = editor->rows[event.event];
    scene_manager_set_scene_state(uhf_app->scene_manager, UHFSceneEdit, row);
    switch(row) {
    case UHFEditRowEpc:
        return uhf_scene_edit_open_bytes(uhf_app, UHFEditEpc);
    case UHFEditRowChip:
        uhf_editor_begin_tid(editor);
        scene_manager_set_scene_state(uhf_app->scene_manager, UHFSceneEditTid, UHFTidMdid);
        scene_manager_next_scene(uhf_app->scene_manager, UHFSceneEditTid);
        return true;
    case UHFEditRowTid:
        return uhf_scene_edit_open_bytes(uhf_app, UHFEditTid);
    case UHFEditRowUser:
        return uhf_scene_edit_open_bytes(uhf_app, UHFEditUser);
    case UHFEditRowKillPwd:
        return uhf_scene_edit_open_bytes(uhf_app, UHFEditKillPwd);
    case UHFEditRowAccessPwd:
        return uhf_scene_edit_open_bytes(uhf_app, UHFEditAccessPwd);
    case UHFEditRowPc:
        return uhf_scene_edit_open_bytes(uhf_app, UHFEditPc);
    case UHFEditRowRfu:
        return uhf_scene_edit_open_bytes(uhf_app, UHFEditRfu);
    case UHFEditRowDone:
        return uhf_scene_edit_done(uhf_app);
    default:
        return true;
    }
}

void uhf_scene_edit_on_exit(void* ctx) {
    UHFApp* uhf_app = ctx;
    uhf_reset_variable_item_list(uhf_app);
}
