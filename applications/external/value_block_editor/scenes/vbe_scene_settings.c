#include "../value_block_editor_i.h"

#include <stdio.h>

enum {
    VbeSettingsIndexStep,
    VbeSettingsIndexCustomStep,
};

static const char* const vbe_step_labels[VBE_STEP_INDEX_COUNT] =
    {"1", "10", "100", "1000", "custom"};

static void vbe_scene_settings_step_changed(VariableItem* item) {
    VbeApp* app = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);

    app->settings.step_index = index;
    variable_item_set_current_value_text(item, vbe_step_labels[index]);
}

static void vbe_scene_settings_sound_changed(VariableItem* item) {
    VbeApp* app = variable_item_get_context(item);
    app->settings.sound = variable_item_get_current_value_index(item) == 1;
    variable_item_set_current_value_text(item, app->settings.sound ? "On" : "Off");
}

static void vbe_scene_settings_enter_callback(void* context, uint32_t index) {
    VbeApp* app = context;
    if(index == VbeSettingsIndexCustomStep) {
        view_dispatcher_send_custom_event(app->view_dispatcher, VbeCustomEventSettingsCustomStep);
    }
}

void vbe_scene_settings_on_enter(void* context) {
    VbeApp* app = context;
    VariableItemList* list = app->variable_item_list;

    VariableItem* item = variable_item_list_add(
        list, "Step", VBE_STEP_INDEX_COUNT, vbe_scene_settings_step_changed, app);
    variable_item_set_current_value_index(item, app->settings.step_index);
    variable_item_set_current_value_text(item, vbe_step_labels[app->settings.step_index]);

    item = variable_item_list_add(list, "Custom step", 1, NULL, app);
    char text[16];
    snprintf(text, sizeof(text), "%lu", (unsigned long)app->settings.custom_step);
    variable_item_set_current_value_text(item, text);

    item = variable_item_list_add(list, "Sound", 2, vbe_scene_settings_sound_changed, app);
    variable_item_set_current_value_index(item, app->settings.sound ? 1 : 0);
    variable_item_set_current_value_text(item, app->settings.sound ? "On" : "Off");

    variable_item_list_set_enter_callback(list, vbe_scene_settings_enter_callback, app);
    variable_item_list_set_selected_item(
        list, scene_manager_get_scene_state(app->scene_manager, VbeSceneSettings));

    vbe_switch_view(app, VbeViewVariableItemList);
}

bool vbe_scene_settings_on_event(void* context, SceneManagerEvent event) {
    VbeApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom &&
       event.event == VbeCustomEventSettingsCustomStep) {
        scene_manager_set_scene_state(
            app->scene_manager, VbeSceneSettings, VbeSettingsIndexCustomStep);
        scene_manager_next_scene(app->scene_manager, VbeSceneCustomStep);
        consumed = true;
    }

    return consumed;
}

void vbe_scene_settings_on_exit(void* context) {
    VbeApp* app = context;
    vbe_settings_save(app->storage, &app->settings);
    variable_item_list_reset(app->variable_item_list);
}
