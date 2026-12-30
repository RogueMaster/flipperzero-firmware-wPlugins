#include "../uhf_app_i.h"

/*
 *  TID Chip. Back keeps what was picked; the editor asks before anything is lost.
 *  Maker            NXP      OK picks from the list of registered makers
 *  Model        UCODE 9      OK picks from the maker's chips
 *  Serial       ..F5E7
 *  Serial Size  < 48 bit
 *  XTID          < On >      the rows below are there only when they apply
 *  ...
 */

// Rows besides the fields of the TID
#define UHF_TID_ROW_SERIAL UHFTidFieldCount
// Fields with more values than this are typed in
#define UHF_TID_PICK_MAX   31

static void uhf_scene_edit_tid_enter_callback(void* ctx, uint32_t index) {
    UHFApp* uhf_app = ctx;
    view_dispatcher_send_custom_event(uhf_app->view_dispatcher, index);
}

static void uhf_scene_edit_tid_show_value(VariableItem* item, UHFEditor* editor, uint8_t row) {
    const UHFTidSpec* spec = &editor->tid;
    uint16_t value = row < UHFTidFieldCount ? spec->value[row] : 0;
    char text[12];
    if(row == UHFTidMdid || row == UHFTidTmn) {
        const char* name = row == UHFTidMdid ? uhf_tag_chip_vendor(spec->value[UHFTidMdid]) :
                                               uhf_tag_chip_model(spec->value[UHFTidMdid], value);
        snprintf(text, sizeof(text), "%03X", value);
        if(row == UHFTidMdid && !value) name = "Choose";
        variable_item_set_current_value_text(item, name ? name : text);
        return;
    }
    if(row == UHF_TID_ROW_SERIAL) {
        // the last bytes are the ones that differ
        size_t size = uhf_tid_serial_bytes(spec->value[UHFTidSerialSize]);
        const uint8_t* end = spec->serial + size;
        snprintf(text, sizeof(text), "..%02X%02X", end[-2], end[-1]);
    } else if(row == UHFTidSerialSize) {
        size_t bits = uhf_tid_serial_bytes(value) * 8;
        snprintf(text, sizeof(text), bits ? "%u bit" : "None", (unsigned)bits);
    } else if(uhf_tid_field_max(row) == 1) {
        snprintf(text, sizeof(text), value ? "On" : "Off");
    } else {
        snprintf(text, sizeof(text), "%u", value);
    }
    variable_item_set_current_value_text(item, text);
}

// Whether other rows come and go with this field
static bool uhf_scene_edit_tid_changes_rows(uint8_t row) {
    return row == UHFTidXtid || row == UHFTidSerialSize || row == UHFTidHasCommands ||
           row == UHFTidHasBlocks || row == UHFTidHasUser || row == UHFTidHasLock ||
           row == UHFTidCmdPermalock || row == UHFTidCmdErase || row == UHFTidCmdWrite;
}

static void uhf_scene_edit_tid_value_changed(VariableItem* item) {
    UHFApp* uhf_app = variable_item_get_context(item);
    UHFEditor* editor = &uhf_app->editor;
    uint8_t index = variable_item_list_get_selected_item_index(uhf_app->variable_item_list);
    uint8_t row = editor->rows[index];
    editor->tid.value[row] = variable_item_get_current_value_index(item);
    uhf_scene_edit_tid_show_value(item, editor, row);
    if(uhf_scene_edit_tid_changes_rows(row)) {
        view_dispatcher_send_custom_event(uhf_app->view_dispatcher, UHFCustomEventEditRowsChanged);
    }
}

static void uhf_scene_edit_tid_add_row(UHFApp* uhf_app, uint8_t row) {
    UHFEditor* editor = &uhf_app->editor;
    const char* label = row == UHF_TID_ROW_SERIAL ? "Serial" : uhf_tid_field_label(row);
    bool pick = row < UHFTidFieldCount && uhf_tid_field_max(row) <= UHF_TID_PICK_MAX;
    VariableItem* item = variable_item_list_add(
        uhf_app->variable_item_list,
        label,
        pick ? uhf_tid_field_max(row) + 1 : 1,
        pick ? uhf_scene_edit_tid_value_changed : NULL,
        uhf_app);
    if(pick) variable_item_set_current_value_index(item, editor->tid.value[row]);
    uhf_scene_edit_tid_show_value(item, editor, row);
    editor->rows[editor->row_count++] = row;
}

// selected is what the row is for, since rows come and go above it, too
static void uhf_scene_edit_tid_build_list(UHFApp* uhf_app, uint8_t selected) {
    UHFEditor* editor = &uhf_app->editor;
    const UHFTidSpec* spec = &editor->tid;
    VariableItemList* list = uhf_app->variable_item_list;

    variable_item_list_reset(list);
    editor->row_count = 0;
    uhf_scene_edit_tid_add_row(uhf_app, UHFTidMdid);
    uhf_scene_edit_tid_add_row(uhf_app, UHFTidTmn);
    // what most people need comes first
    if(uhf_tid_field_present(spec, UHFTidSerialSize)) {
        if(spec->value[UHFTidSerialSize]) uhf_scene_edit_tid_add_row(uhf_app, UHF_TID_ROW_SERIAL);
        uhf_scene_edit_tid_add_row(uhf_app, UHFTidSerialSize);
    }
    for(uint8_t field = 0; field <= UHFTidHasLock; field++) {
        if(field == UHFTidMdid || field == UHFTidTmn || field == UHFTidSerialSize) continue;
        if(!uhf_tid_field_present(spec, field)) continue;
        uhf_scene_edit_tid_add_row(uhf_app, field);
        // a segment's fields go right under the switch that adds it
        for(uint8_t part = UHFTidHasLock + 1; part < UHFTidFieldCount; part++) {
            if(uhf_tid_field_segment(part) == field && uhf_tid_field_present(spec, part)) {
                uhf_scene_edit_tid_add_row(uhf_app, part);
            }
        }
    }
    for(uint8_t i = 0; i < editor->row_count; i++) {
        if(editor->rows[i] == selected) variable_item_list_set_selected_item(list, i);
    }
}

void uhf_scene_edit_tid_on_enter(void* ctx) {
    UHFApp* uhf_app = ctx;
    uhf_scene_edit_tid_build_list(
        uhf_app, scene_manager_get_scene_state(uhf_app->scene_manager, UHFSceneEditTid));
    variable_item_list_set_enter_callback(
        uhf_app->variable_item_list, uhf_scene_edit_tid_enter_callback, uhf_app);
    view_dispatcher_switch_to_view(uhf_app->view_dispatcher, UHFViewVariableItemList);
}

static void uhf_scene_edit_tid_open_row(UHFApp* uhf_app, uint8_t row) {
    UHFEditor* editor = &uhf_app->editor;
    scene_manager_set_scene_state(uhf_app->scene_manager, UHFSceneEditTid, row);
    if(row == UHFTidMdid || row == UHFTidTmn) {
        // without a maker there are no models to pick from
        bool models = row == UHFTidTmn && editor->tid.value[UHFTidMdid];
        scene_manager_set_scene_state(
            uhf_app->scene_manager,
            UHFSceneEditChip,
            models ? UHFChipListModels : UHFChipListVendors);
        scene_manager_next_scene(uhf_app->scene_manager, UHFSceneEditChip);
    } else if(row == UHF_TID_ROW_SERIAL) {
        editor->target = UHFEditTidSerial;
        scene_manager_next_scene(uhf_app->scene_manager, UHFSceneEditBytes);
    } else if(uhf_tid_field_max(row) > UHF_TID_PICK_MAX) {
        editor->number_field = row;
        scene_manager_next_scene(uhf_app->scene_manager, UHFSceneEditNumber);
    }
}

bool uhf_scene_edit_tid_on_event(void* ctx, SceneManagerEvent event) {
    UHFApp* uhf_app = ctx;
    UHFEditor* editor = &uhf_app->editor;
    if(event.type == SceneManagerEventTypeBack) {
        if(uhf_editor_store_tid(editor) || !uhf_editor_tid_changed(editor)) return false;
        DialogMessageButton button = uhf_ask(uhf_app, "No Maker\nChosen", "Discard", "Choose");
        if(button == DialogMessageButtonLeft) return false;
        if(button == DialogMessageButtonRight) {
            uhf_scene_edit_tid_open_row(uhf_app, UHFTidMdid);
        }
        return true; // Back again: go on editing
    }
    if(event.type != SceneManagerEventTypeCustom) return false;
    if(event.event == UHFCustomEventEditRowsChanged) {
        uint8_t index = variable_item_list_get_selected_item_index(uhf_app->variable_item_list);
        uhf_scene_edit_tid_build_list(uhf_app, editor->rows[index]);
        return true;
    }
    if(event.event >= editor->row_count) return false;

    uhf_scene_edit_tid_open_row(uhf_app, editor->rows[event.event]);
    return true;
}

void uhf_scene_edit_tid_on_exit(void* ctx) {
    UHFApp* uhf_app = ctx;
    uhf_reset_variable_item_list(uhf_app);
}
