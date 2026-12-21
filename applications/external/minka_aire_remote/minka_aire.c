#include "minka_aire.h"

#include <furi.h>

#define TICK_MS 100

static void (*const scene_on_enter[])(void*) = {
    [MinkaSceneControl] = minka_scene_control_on_enter,
    [MinkaSceneRooms] = minka_scene_rooms_on_enter,
    [MinkaSceneRoomEdit] = minka_scene_room_edit_on_enter,
    [MinkaSceneRoomName] = minka_scene_room_name_on_enter,
    [MinkaSceneRoomLearn] = minka_scene_room_learn_on_enter,
};

static bool (*const scene_on_event[])(void*, SceneManagerEvent) = {
    [MinkaSceneControl] = minka_scene_control_on_event,
    [MinkaSceneRooms] = minka_scene_rooms_on_event,
    [MinkaSceneRoomEdit] = minka_scene_room_edit_on_event,
    [MinkaSceneRoomName] = minka_scene_room_name_on_event,
    [MinkaSceneRoomLearn] = minka_scene_room_learn_on_event,
};

static void (*const scene_on_exit[])(void*) = {
    [MinkaSceneControl] = minka_scene_control_on_exit,
    [MinkaSceneRooms] = minka_scene_rooms_on_exit,
    [MinkaSceneRoomEdit] = minka_scene_room_edit_on_exit,
    [MinkaSceneRoomName] = minka_scene_room_name_on_exit,
    [MinkaSceneRoomLearn] = minka_scene_room_learn_on_exit,
};

static const SceneManagerHandlers scene_handlers = {
    .on_enter_handlers = scene_on_enter,
    .on_event_handlers = scene_on_event,
    .on_exit_handlers = scene_on_exit,
    .scene_num = MinkaSceneCount,
};

static bool minka_app_custom_event(void* context, uint32_t event) {
    MinkaApp* app = context;
    return scene_manager_handle_custom_event(app->scene_manager, event);
}

static bool minka_app_back_event(void* context) {
    MinkaApp* app = context;
    return scene_manager_handle_back_event(app->scene_manager);
}

static void minka_app_tick_event(void* context) {
    MinkaApp* app = context;
    scene_manager_handle_tick_event(app->scene_manager);
}

bool minka_app_press(MinkaApp* app, const MinkaRoom* room, MinkaButton button) {
    if(minka_radio_press(app->radio, room->remote, room->address, button)) return true;

    uint32_t khz = minka_remotes[room->remote].frequency / 1000;
    FuriString* text = furi_string_alloc_printf(
        "This firmware doesn't allow\n%lu.%03lu MHz in your region", khz / 1000, khz % 1000);
    DialogMessage* message = dialog_message_alloc();
    dialog_message_set_header(message, "Can't transmit", 64, 4, AlignCenter, AlignTop);
    dialog_message_set_text(message, furi_string_get_cstr(text), 64, 32, AlignCenter, AlignCenter);
    dialog_message_set_buttons(message, NULL, "OK", NULL);
    dialog_message_show(app->dialogs, message);
    dialog_message_free(message);
    furi_string_free(text);
    return false;
}

void minka_app_save_rooms(MinkaApp* app) {
    if(!app->rooms_changed) return;
    app->rooms_changed = false;
    if(!minka_rooms_save(&app->rooms)) {
        dialog_message_show_storage_error(app->dialogs, "Can't save rooms");
    }
}

static MinkaApp* minka_app_alloc(void) {
    MinkaApp* app = malloc(sizeof(MinkaApp));
    app->radio = minka_radio_alloc();
    minka_rooms_load(&app->rooms);

    app->gui = furi_record_open(RECORD_GUI);
    app->dialogs = furi_record_open(RECORD_DIALOGS);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);

    app->scene_manager = scene_manager_alloc(&scene_handlers, app);
    app->view_dispatcher = view_dispatcher_alloc();
    ViewDispatcher* dispatcher = app->view_dispatcher;
    view_dispatcher_set_event_callback_context(dispatcher, app);
    view_dispatcher_set_custom_event_callback(dispatcher, minka_app_custom_event);
    view_dispatcher_set_navigation_event_callback(dispatcher, minka_app_back_event);
    view_dispatcher_set_tick_event_callback(dispatcher, minka_app_tick_event, TICK_MS);

    app->control_view = minka_control_view_alloc(app);
    view_dispatcher_add_view(dispatcher, MinkaViewControl, app->control_view);
    app->submenu = submenu_alloc();
    view_dispatcher_add_view(dispatcher, MinkaViewSubmenu, submenu_get_view(app->submenu));
    app->list = variable_item_list_alloc();
    view_dispatcher_add_view(dispatcher, MinkaViewList, variable_item_list_get_view(app->list));
    app->text_input = text_input_alloc();
    view_dispatcher_add_view(dispatcher, MinkaViewTextInput, text_input_get_view(app->text_input));
    app->popup = popup_alloc();
    view_dispatcher_add_view(dispatcher, MinkaViewPopup, popup_get_view(app->popup));

    view_dispatcher_attach_to_gui(dispatcher, app->gui, ViewDispatcherTypeFullscreen);
    return app;
}

static void minka_app_free(MinkaApp* app) {
    for(uint32_t view = 0; view < MinkaViewCount; view++) {
        view_dispatcher_remove_view(app->view_dispatcher, view);
    }
    view_free(app->control_view);
    submenu_free(app->submenu);
    variable_item_list_free(app->list);
    text_input_free(app->text_input);
    popup_free(app->popup);

    view_dispatcher_free(app->view_dispatcher);
    scene_manager_free(app->scene_manager);

    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_DIALOGS);
    furi_record_close(RECORD_GUI);

    minka_radio_free(app->radio);
    free(app);
}

int32_t minka_aire_app(void* p) {
    UNUSED(p);
    MinkaApp* app = minka_app_alloc();
    scene_manager_next_scene(app->scene_manager, MinkaSceneControl);
    view_dispatcher_run(app->view_dispatcher);
    minka_app_save_rooms(app);
    minka_app_free(app);
    return 0;
}
