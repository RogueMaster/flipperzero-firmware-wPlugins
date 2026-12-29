#include "../settings/subghz_wardriving_settings.h"
#include "../helpers/subghz_wardriving_api.h"

#include <loader/firmware_api/firmware_api.h>

#define PLUGIN_PATH APP_ASSETS_PATH("plugins/" SUBGHZ_SETTINGS_PLUGIN_APP_ID ".fal")

// The plugin and the rows, 7K at the peak. An allocation that does not fit reboots the Flipper
#define PLUGIN_BLOCK (7 * 1024)
#define PLUGIN_HEAP  (10 * 1024)

static bool subghz_settings_has_room(void) {
    return (memmgr_heap_get_max_free_block() >= PLUGIN_BLOCK) &&
           (memmgr_get_free_heap() >= PLUGIN_HEAP);
}

static void subghz_settings_unload(SubGhz* subghz) {
    plugin_manager_free(subghz->settings_plugin);
    subghz->settings_plugin = NULL;
    composite_api_resolver_free(subghz->settings_api);
    subghz->settings_api = NULL;
}

static const SubGhzSettingsFill* subghz_settings_load(SubGhz* subghz) {
    subghz->settings_api = composite_api_resolver_alloc();
    composite_api_resolver_add(subghz->settings_api, firmware_api_interface);
    composite_api_resolver_add(subghz->settings_api, subghz_wardriving_api_interface);
    subghz->settings_plugin = plugin_manager_alloc(
        SUBGHZ_SETTINGS_PLUGIN_APP_ID,
        SUBGHZ_SETTINGS_PLUGIN_VERSION,
        composite_api_resolver_get(subghz->settings_api));

    if(plugin_manager_load_single(subghz->settings_plugin, PLUGIN_PATH) ==
       PluginManagerErrorNone) {
        return plugin_manager_get_ep(subghz->settings_plugin, 0);
    }
    subghz_settings_unload(subghz);
    return NULL;
}

static void subghz_settings_on_enter(SubGhz* subghz, SubGhzSettings screen) {
    // A signal that comes in now would take the memory that is checked next
    subghz_radio_stop(subghz);

    bool room = subghz_settings_has_room();
    // Not with borrowed memory: a new signal could sit in it for good
    const bool receives =
        room && scene_manager_has_previous_scene(subghz->scene_manager, SubGhzSceneReceiver);
    if(!room) {
        // The list is nearly full. Borrow what is held for the next send
        subghz_wardriving_txrx_tx_block_drop();
        room = subghz_settings_has_room();
    }
    const SubGhzSettingsFill* fill = room ? subghz_settings_load(subghz) : NULL;
    if(!fill) {
        dialog_message_show_storage_error(
            subghz->dialogs,
            room ? "Cannot open\nsettings" : "Cannot open\nsettings:\nmemory full");
        view_dispatcher_send_custom_event(
            subghz->view_dispatcher, SubGhzCustomEventSceneSettingBack);
        return;
    }
    fill[screen](subghz);
    if(receives) subghz_rx_restart(subghz);
    view_dispatcher_switch_to_view(subghz->view_dispatcher, SubGhzViewIdVariableItemList);
}

static bool subghz_settings_on_event(void* context, SceneManagerEvent event) {
    SubGhz* subghz = context;
    if(event.type != SceneManagerEventTypeCustom) return false;

    switch(event.event) {
    case SubGhzCustomEventSceneSettingRepeater:
        scene_manager_next_scene(subghz->scene_manager, SubGhzSceneNeedSaving);
        return true;
    case SubGhzCustomEventSceneSettingGps:
        scene_manager_next_scene(subghz->scene_manager, SubGhzSceneGps);
        return true;
    case SubGhzCustomEventSceneSettingBack:
        scene_manager_previous_scene(subghz->scene_manager);
        return true;
    default:
        return false;
    }
}

static void subghz_settings_no_enter_callback(void* context, uint32_t index) {
    UNUSED(context);
    UNUSED(index);
}

static void subghz_settings_on_exit(void* context) {
    SubGhz* subghz = context;
    if(!subghz->settings_plugin) return;
    // The list keeps this one after a reset, and it is in the plugin
    variable_item_list_set_enter_callback(
        subghz->variable_item_list, subghz_settings_no_enter_callback, NULL);
    variable_item_list_set_selected_item(subghz->variable_item_list, 0);
    variable_item_list_reset(subghz->variable_item_list);
    subghz_settings_unload(subghz);
    // Not next to the radio thread, which changes the block for each new signal
    if(subghz->state_notifications == SubGhzNotificationStateIDLE) {
        subghz_wardriving_txrx_tx_block_take_back();
    }
    subghz_settings_save(subghz);
}

static void subghz_settings_gps_on_exit(void* context) {
    subghz_settings_on_exit(context);
    // Not before the plugin is gone: a source needs memory as well
    subghz_gps_reload(context);
}

// The scene table takes the shared handlers directly
#define SUBGHZ_SETTINGS_SCENE(name, screen, exit_handler)                       \
    void subghz_scene_##name##_on_enter(void* context) {                        \
        subghz_settings_on_enter(context, screen);                              \
    }                                                                           \
    bool subghz_scene_##name##_on_event(void* context, SceneManagerEvent event) \
        __attribute__((alias("subghz_settings_on_event")));                     \
    void subghz_scene_##name##_on_exit(void* context) __attribute__((alias(#exit_handler)));

SUBGHZ_SETTINGS_SCENE(receiver_config, SubGhzSettingsConfig, subghz_settings_on_exit)
SUBGHZ_SETTINGS_SCENE(radio_settings, SubGhzSettingsRadio, subghz_settings_on_exit)
SUBGHZ_SETTINGS_SCENE(gps_settings, SubGhzSettingsGps, subghz_settings_gps_on_exit)
