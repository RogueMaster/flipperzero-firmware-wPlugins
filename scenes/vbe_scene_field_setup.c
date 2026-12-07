#include "../value_block_editor_i.h"

#include <stdio.h>

enum {
    IdxSector,
    IdxBlock,
    IdxOffset,
    IdxLength,
    IdxOrder,
    IdxSign,
    IdxLast, // Open field (with data), Save/Update layout, Delete layout follow
};

static const uint8_t lengths[5] = {1, 2, 3, 4, 8};

// The scene exists once at a time, so the items can be kept here.
static VariableItem* item_offset;
static VariableItem* item_open;
static uint8_t idx_open, idx_save, idx_delete; // idx_* = 0xFF when the row is not shown

static uint8_t length_index(uint8_t length) {
    for(uint8_t i = 0; i < 5; i++) {
        if(lengths[i] == length) return i;
    }
    return 0;
}

static void refresh_open_item(VbeApp* app) {
    if(!item_open) return;
    const VbeField* f = &app->setup_field;
    char text[28];
    if(!vbe_session_sector_available(app->session, f->sector)) {
        snprintf(text, sizeof(text), "locked");
    } else {
        vbe_num_to_str(vbe_session_field_get(app->session, f), text, sizeof(text));
    }
    variable_item_set_current_value_text(item_open, text);
}

static void on_sector(VariableItem* item) {
    VbeApp* app = variable_item_get_context(item);
    app->setup_field.sector = variable_item_get_current_value_index(item);
    char t[8];
    snprintf(t, sizeof(t), "%d", app->setup_field.sector);
    variable_item_set_current_value_text(item, t);
    refresh_open_item(app);
}

static void on_block(VariableItem* item) {
    VbeApp* app = variable_item_get_context(item);
    app->setup_field.block = variable_item_get_current_value_index(item);
    char t[8];
    snprintf(t, sizeof(t), "%d", app->setup_field.block);
    variable_item_set_current_value_text(item, t);
    refresh_open_item(app);
}

static void on_offset(VariableItem* item) {
    VbeApp* app = variable_item_get_context(item);
    app->setup_field.offset = variable_item_get_current_value_index(item);
    char t[8];
    snprintf(t, sizeof(t), "%d", app->setup_field.offset);
    variable_item_set_current_value_text(item, t);
    refresh_open_item(app);
}

static void on_length(VariableItem* item) {
    VbeApp* app = variable_item_get_context(item);
    VbeField* f = &app->setup_field;
    f->length = lengths[variable_item_get_current_value_index(item)];
    char t[8];
    snprintf(t, sizeof(t), "%d B", f->length);
    variable_item_set_current_value_text(item, t);

    // The field must stay inside the block: cut the offset.
    if(f->offset > 16 - f->length) f->offset = 16 - f->length;
    variable_item_set_values_count(item_offset, 17 - f->length);
    variable_item_set_current_value_index(item_offset, f->offset);
    snprintf(t, sizeof(t), "%d", f->offset);
    variable_item_set_current_value_text(item_offset, t);
    refresh_open_item(app);
}

static void on_order(VariableItem* item) {
    VbeApp* app = variable_item_get_context(item);
    app->setup_field.little_endian = variable_item_get_current_value_index(item) == 0;
    variable_item_set_current_value_text(item, app->setup_field.little_endian ? "LE" : "BE");
    refresh_open_item(app);
}

static void on_sign(VariableItem* item) {
    VbeApp* app = variable_item_get_context(item);
    app->setup_field.is_signed = variable_item_get_current_value_index(item) == 1;
    variable_item_set_current_value_text(item, app->setup_field.is_signed ? "signed" : "unsigned");
    refresh_open_item(app);
}

static void enter_callback(void* context, uint32_t index) {
    VbeApp* app = context;
    if(index == idx_open) {
        view_dispatcher_send_custom_event(app->view_dispatcher, VbeCustomEventFieldSetupOpen);
    } else if(index == idx_save) {
        view_dispatcher_send_custom_event(app->view_dispatcher, VbeCustomEventFieldSetupSave);
    } else if(index == idx_delete) {
        view_dispatcher_send_custom_event(app->view_dispatcher, VbeCustomEventFieldSetupDelete);
    }
}

void vbe_scene_field_setup_on_enter(void* context) {
    VbeApp* app = context;
    VariableItemList* list = app->variable_item_list;
    const VbeField* f = &app->setup_field;
    VariableItem* item;
    char t[8];

    item = variable_item_list_add(list, "Sector", 16, on_sector, app);
    variable_item_set_current_value_index(item, f->sector);
    snprintf(t, sizeof(t), "%d", f->sector);
    variable_item_set_current_value_text(item, t);

    item = variable_item_list_add(list, "Block", 3, on_block, app); // never the trailer
    variable_item_set_current_value_index(item, f->block);
    snprintf(t, sizeof(t), "%d", f->block);
    variable_item_set_current_value_text(item, t);

    item_offset = variable_item_list_add(list, "Offset", 17 - f->length, on_offset, app);
    variable_item_set_current_value_index(item_offset, f->offset);
    snprintf(t, sizeof(t), "%d", f->offset);
    variable_item_set_current_value_text(item_offset, t);

    item = variable_item_list_add(list, "Length", 5, on_length, app);
    variable_item_set_current_value_index(item, length_index(f->length));
    snprintf(t, sizeof(t), "%d B", f->length);
    variable_item_set_current_value_text(item, t);

    item = variable_item_list_add(list, "Byte order", 2, on_order, app);
    variable_item_set_current_value_index(item, f->little_endian ? 0 : 1);
    variable_item_set_current_value_text(item, f->little_endian ? "LE" : "BE");

    item = variable_item_list_add(list, "Sign", 2, on_sign, app);
    variable_item_set_current_value_index(item, f->is_signed ? 1 : 0);
    variable_item_set_current_value_text(item, f->is_signed ? "signed" : "unsigned");

    const bool editing = app->setup_layout >= 0 && app->setup_layout < app->layout_count;
    uint8_t row = IdxLast;
    idx_open = idx_save = idx_delete = 0xFF;
    item_open = NULL;
    if(!app->standalone) {
        idx_open = row++;
        item_open = variable_item_list_add(list, "Open field", 1, NULL, app);
        refresh_open_item(app);
    }
    idx_save = row++;
    variable_item_list_add(list, editing ? "Update layout" : "Save layout", 1, NULL, app);
    if(editing) {
        idx_delete = row++;
        variable_item_list_add(list, "Delete layout", 1, NULL, app);
    }

    variable_item_list_set_enter_callback(list, enter_callback, app);
    variable_item_list_set_selected_item(
        list, scene_manager_get_scene_state(app->scene_manager, VbeSceneFieldSetup));
    vbe_switch_view(app, VbeViewVariableItemList);

    if(app->open_pending) {
        view_dispatcher_send_custom_event(app->view_dispatcher, VbeCustomEventOpenPending);
    }
}

bool vbe_scene_field_setup_on_event(void* context, SceneManagerEvent event) {
    VbeApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == VbeCustomEventFieldSetupOpen) {
            scene_manager_set_scene_state(app->scene_manager, VbeSceneFieldSetup, idx_open);
            const VbeField f = app->setup_field;
            vbe_open_field(app, &f, app->setup_layout, VbeSceneFieldSetup);
            consumed = true;
        } else if(event.event == VbeCustomEventFieldSetupSave) {
            scene_manager_set_scene_state(app->scene_manager, VbeSceneFieldSetup, idx_save);
            consumed = true;
            app->name_from_setup = true;
            if(app->setup_layout >= 0 && app->setup_layout < app->layout_count) {
                app->layouts[app->setup_layout].field = app->setup_field;
                app->pending_toast =
                    vbe_layouts_save(app->storage, app->layouts, app->layout_count) ?
                        "Layout updated" :
                        "Updated here, not on SD";
                scene_manager_search_and_switch_to_previous_scene(
                    app->scene_manager, VbeSceneAdvanced);
            } else if(app->layout_count >= VBE_LAYOUTS_MAX) {
                app->pending_toast = "Layout list is full";
                scene_manager_search_and_switch_to_previous_scene(
                    app->scene_manager, VbeSceneAdvanced);
            } else {
                scene_manager_next_scene(app->scene_manager, VbeSceneLayoutName);
            }
        } else if(event.event == VbeCustomEventFieldSetupDelete) {
            scene_manager_set_scene_state(app->scene_manager, VbeSceneFieldSetup, idx_delete);
            consumed = true;
            app->name_from_setup = true;
            app->edit_layout = app->setup_layout;
            scene_manager_next_scene(app->scene_manager, VbeSceneDeleteLayout);
        } else if(event.event == VbeCustomEventOpenPending) {
            app->open_pending = false;
            scene_manager_next_scene(app->scene_manager, app->open_target);
            consumed = true;
        }
    }
    return consumed;
}

void vbe_scene_field_setup_on_exit(void* context) {
    VbeApp* app = context;
    variable_item_list_reset(app->variable_item_list);
}
