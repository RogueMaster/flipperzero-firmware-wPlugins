#include "../flipperlog.h"

static void flipperlog_scene_settings_on_change(VariableItem* item) {
    FlipperLogApp* app = variable_item_get_context(item);

    // ? rows are added in the order of the FlipperLogSetting enum, so the row number is the setting
    const size_t setting = variable_item_list_get_selected_item_index(app->variable_item_list);
    const FlipperLogOption* option =
        &flipperlog_setting_info[setting].options[variable_item_get_current_value_index(item)];

    app->settings.values[setting] = option->value;
    variable_item_set_current_value_text(item, option->label);
}

void flipperlog_scene_settings_on_enter(void* context) {
    FlipperLogApp* app = context;

    for(size_t setting = 0; setting < FlipperLogSettingCount; setting++) {
        const FlipperLogSettingInfo* info = &flipperlog_setting_info[setting];
        const size_t index = flipperlog_settings_option_index(&app->settings, setting);

        VariableItem* item = variable_item_list_add(
            app->variable_item_list,
            info->name,
            info->options_count,
            flipperlog_scene_settings_on_change,
            app);
        variable_item_set_current_value_index(item, index);
        variable_item_set_current_value_text(item, info->options[index].label);
    }

    view_dispatcher_switch_to_view(app->view_dispatcher, FlipperLogViewIdSettings);
}

bool flipperlog_scene_settings_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);

    return false;
}

void flipperlog_scene_settings_on_exit(void* context) {
    FlipperLogApp* app = context;

    variable_item_list_reset(app->variable_item_list);

    if(!flipperlog_settings_equal(&app->applied_settings, &app->settings)) {
        flipperlog_settings_save(&app->settings);
        flipperlog_app_apply_settings(app);
    }
}
