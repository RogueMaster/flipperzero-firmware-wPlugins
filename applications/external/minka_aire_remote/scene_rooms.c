#include "minka_aire.h"

// ---- Rooms: pick one to edit, or add one ----

static void rooms_selected(void* context, uint32_t index) {
    MinkaApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, index);
}

void minka_scene_rooms_on_enter(void* context) {
    MinkaApp* app = context;
    MinkaRooms* rooms = &app->rooms;
    submenu_set_header(app->submenu, "Rooms");
    for(uint8_t i = 0; i < rooms->count; i++) {
        submenu_add_item(app->submenu, rooms->items[i].name, i, rooms_selected, app);
    }
    if(rooms->count < MINKA_ROOMS_MAX) {
        submenu_add_item(app->submenu, "+ Add room", rooms->count, rooms_selected, app);
    }
    submenu_set_selected_item(
        app->submenu, scene_manager_get_scene_state(app->scene_manager, MinkaSceneRooms));
    view_dispatcher_switch_to_view(app->view_dispatcher, MinkaViewSubmenu);
}

bool minka_scene_rooms_on_event(void* context, SceneManagerEvent event) {
    MinkaApp* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;
    if(event.event == app->rooms.count) {
        minka_rooms_add(&app->rooms);
        app->rooms_changed = true;
    }
    app->edit_index = event.event;
    memset(app->edit_addresses, MINKA_DEFAULT_ADDRESS, sizeof(app->edit_addresses));
    scene_manager_set_scene_state(app->scene_manager, MinkaSceneRooms, event.event);
    scene_manager_set_scene_state(app->scene_manager, MinkaSceneRoomEdit, 0);
    scene_manager_next_scene(app->scene_manager, MinkaSceneRoomEdit);
    return true;
}

void minka_scene_rooms_on_exit(void* context) {
    MinkaApp* app = context;
    submenu_reset(app->submenu);
}

// ---- Edit one room ----

typedef enum {
    EditRowName,
    EditRowRemote,
    EditRowAddress,
    EditRowLearn,
    EditRowReverse,
    EditRowDelete,
    EditEventRemoteChanged, // not a row, but shares their events
} EditRow;

static MinkaRoom* edited_room(MinkaApp* app) {
    return &app->rooms.items[app->edit_index];
}

// VariableItemList can't count to 256 or wrap around. So the address row always sits on the
// middle one of three values, and steps the address whenever it gets moved off it.
#define STEPPER_VALUES 3
#define STEPPER_MIDDLE 1

static void edit_address_changed(VariableItem* item) {
    MinkaApp* app = variable_item_get_context(item);
    MinkaRoom* room = edited_room(app);

    int8_t step = variable_item_get_current_value_index(item) - STEPPER_MIDDLE;
    variable_item_set_current_value_index(item, STEPPER_MIDDLE);
    if(step) {
        room->address = minka_address_step(room->remote, room->address, step);
        app->rooms_changed = true;
    }

    char text[4];
    snprintf(text, sizeof(text), "%02X", room->address);
    variable_item_set_current_value_text(item, text);
}

static void edit_remote_changed(VariableItem* item) {
    MinkaApp* app = variable_item_get_context(item);
    MinkaRoom* room = edited_room(app);
    app->edit_addresses[room->remote] = room->address;
    room->remote = variable_item_get_current_value_index(item);
    room->address = app->edit_addresses[room->remote];
    app->rooms_changed = true;
    variable_item_set_current_value_text(item, minka_remotes[room->remote].name);
    view_dispatcher_send_custom_event(app->view_dispatcher, EditEventRemoteChanged);
}

static void edit_entered(void* context, uint32_t index) {
    MinkaApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, index);
}

void minka_scene_room_edit_on_enter(void* context) {
    MinkaApp* app = context;
    MinkaRoom* room = edited_room(app);

    // Order must match EditRow
    VariableItem* item = variable_item_list_add(app->list, "Name", 1, NULL, NULL);
    variable_item_set_current_value_text(item, room->name);
    item = variable_item_list_add(
        app->list, "Remote LED", MinkaRemoteCount, edit_remote_changed, app);
    variable_item_set_current_value_index(item, room->remote);
    variable_item_set_current_value_text(item, minka_remotes[room->remote].name);
    item = variable_item_list_add(app->list, "Address", STEPPER_VALUES, edit_address_changed, app);
    variable_item_set_current_value_index(item, STEPPER_MIDDLE);
    edit_address_changed(item); // sets the text
    variable_item_list_add(app->list, "Learn from remote", 1, NULL, NULL);
    variable_item_list_add(app->list, "Reverse fan", 1, NULL, NULL);
    if(app->rooms.count > 1) {
        variable_item_list_add(app->list, "Delete room", 1, NULL, NULL);
    }

    variable_item_list_set_enter_callback(app->list, edit_entered, app);
    variable_item_list_set_selected_item(
        app->list, scene_manager_get_scene_state(app->scene_manager, MinkaSceneRoomEdit));
    view_dispatcher_switch_to_view(app->view_dispatcher, MinkaViewList);
}

static bool edit_confirm_delete(MinkaApp* app) {
    DialogMessage* message = dialog_message_alloc();
    dialog_message_set_header(message, "Delete room?", 64, 4, AlignCenter, AlignTop);
    dialog_message_set_text(message, edited_room(app)->name, 64, 32, AlignCenter, AlignCenter);
    dialog_message_set_buttons(message, "Cancel", NULL, "Delete");
    bool confirmed = dialog_message_show(app->dialogs, message) == DialogMessageButtonRight;
    dialog_message_free(message);
    return confirmed;
}

bool minka_scene_room_edit_on_event(void* context, SceneManagerEvent event) {
    MinkaApp* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;
    if(event.event == EditEventRemoteChanged) {
        // Rebuild the list, because the address changes too. This would scroll the list if the
        // remote was any further down than the second row.
        scene_manager_set_scene_state(app->scene_manager, MinkaSceneRoomEdit, EditRowRemote);
        minka_scene_room_edit_on_exit(app);
        minka_scene_room_edit_on_enter(app);
        return true;
    }
    scene_manager_set_scene_state(app->scene_manager, MinkaSceneRoomEdit, event.event);
    switch(event.event) {
    case EditRowName:
        scene_manager_next_scene(app->scene_manager, MinkaSceneRoomName);
        return true;
    case EditRowLearn:
        scene_manager_next_scene(app->scene_manager, MinkaSceneRoomLearn);
        return true;
    case EditRowReverse:
        // A tap, like the button on a real remote. Fans that can't reverse ignore it.
        if(minka_app_press(app, edited_room(app), MinkaButtonFanReverse)) {
            minka_radio_release(app->radio);
            notification_message(app->notifications, &sequence_blink_magenta_100);
        }
        return true;
    case EditRowDelete:
        if(edit_confirm_delete(app)) {
            minka_rooms_remove(&app->rooms, app->edit_index);
            app->rooms_changed = true;
            scene_manager_set_scene_state(app->scene_manager, MinkaSceneRooms, 0);
            scene_manager_previous_scene(app->scene_manager);
        }
        return true;
    default:
        return false;
    }
}

void minka_scene_room_edit_on_exit(void* context) {
    MinkaApp* app = context;
    variable_item_list_reset(app->list);
}

// ---- Room name ----

static void name_entered(void* context) {
    MinkaApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, 0);
}

void minka_scene_room_name_on_enter(void* context) {
    MinkaApp* app = context;
    strlcpy(app->edit_name, edited_room(app)->name, sizeof(app->edit_name));
    text_input_set_header_text(app->text_input, "Room name");
    text_input_set_result_callback(
        app->text_input, name_entered, app, app->edit_name, sizeof(app->edit_name), true);
    view_dispatcher_switch_to_view(app->view_dispatcher, MinkaViewTextInput);
}

bool minka_scene_room_name_on_event(void* context, SceneManagerEvent event) {
    MinkaApp* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;
    strlcpy(edited_room(app)->name, app->edit_name, sizeof(app->edit_name));
    app->rooms_changed = true;
    scene_manager_previous_scene(app->scene_manager);
    return true;
}

void minka_scene_room_name_on_exit(void* context) {
    MinkaApp* app = context;
    text_input_reset(app->text_input);
}

// ---- Learn the kind and address of a remote ----

void minka_scene_room_learn_on_enter(void* context) {
    MinkaApp* app = context;
    popup_set_header(app->popup, "Learn remote", 64, 4, AlignCenter, AlignTop);
    popup_set_text(
        app->popup,
        "Hold the stop button\non the original remote",
        64,
        34,
        AlignCenter,
        AlignCenter);
    view_dispatcher_switch_to_view(app->view_dispatcher, MinkaViewPopup);
    minka_radio_listen_start(app->radio);
    notification_message(app->notifications, &sequence_blink_start_cyan);
}

bool minka_scene_room_learn_on_event(void* context, SceneManagerEvent event) {
    MinkaApp* app = context;
    if(event.type != SceneManagerEventTypeTick) return false;
    MinkaRoom* room = edited_room(app);
    if(minka_radio_listen_result(app->radio, &room->remote, &room->address)) {
        app->rooms_changed = true;
        scene_manager_previous_scene(app->scene_manager);
        notification_message(app->notifications, &sequence_success);
    }
    return true;
}

void minka_scene_room_learn_on_exit(void* context) {
    MinkaApp* app = context;
    minka_radio_listen_stop(app->radio);
    notification_message(app->notifications, &sequence_blink_stop);
    popup_reset(app->popup);
}
