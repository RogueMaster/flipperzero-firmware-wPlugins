#include "../seader_i.h"

static void seader_scene_plugin_settings_callback(void* context, uint32_t index) {
    Seader* seader = context;
    view_dispatcher_send_custom_event(seader->view_dispatcher, index);
}

static void seader_scene_plugin_settings_popup_callback(void* context) {
    Seader* seader = context;
    view_dispatcher_send_custom_event(seader->view_dispatcher, SeaderCustomEventViewExit);
}

static const char* seader_scene_plugin_settings_label(SeaderPluginId plugin, bool enabled) {
    switch(plugin) {
    case SeaderPluginUhf:
        return enabled ? "UHF: On" : "UHF: Off";
    case SeaderPluginWiegand:
        return enabled ? "Wiegand: On" : "Wiegand: Off";
    case SeaderPluginUsbCcid:
        return enabled ? "USB CCID: On" : "USB CCID: Off";
    default:
        return "Unknown plugin";
    }
}

static void seader_scene_plugin_settings_show_menu(Seader* seader, uint32_t selected) {
    Submenu* submenu = seader_get_submenu(seader);
    if(!submenu) return;
    submenu_reset(submenu);
    submenu_set_header(submenu, "Plugins");
    for(SeaderPluginId plugin = SeaderPluginUhf; plugin < SeaderPluginCount; plugin++) {
        submenu_add_item(
            submenu,
            seader_scene_plugin_settings_label(
                plugin, seader_plugin_settings_is_enabled(&seader->plugin_settings, plugin)),
            plugin,
            seader_scene_plugin_settings_callback,
            seader);
    }
    submenu_set_selected_item(submenu, selected);
    view_dispatcher_switch_to_view(seader->view_dispatcher, SeaderViewMenu);
}

static void seader_scene_plugin_settings_reject(Seader* seader) {
    notification_message(seader->notifications, &sequence_error);
    popup_reset(seader->popup);
    popup_set_header(seader->popup, "Plugin unavailable", 64, 12, AlignCenter, AlignTop);
    popup_set_text(seader->popup, seader->read_error, 64, 32, AlignCenter, AlignTop);
    popup_set_timeout(seader->popup, 2500U);
    popup_set_context(seader->popup, seader);
    popup_set_callback(seader->popup, seader_scene_plugin_settings_popup_callback);
    popup_enable_timeout(seader->popup);
    view_dispatcher_switch_to_view(seader->view_dispatcher, SeaderViewPopup);
}

void seader_scene_plugin_settings_on_enter(void* context) {
    Seader* seader = context;
    seader_scene_plugin_settings_show_menu(
        seader,
        scene_manager_get_scene_state(seader->scene_manager, SeaderScenePluginSettings));
}

bool seader_scene_plugin_settings_on_event(void* context, SceneManagerEvent event) {
    Seader* seader = context;
    if(event.type != SceneManagerEventTypeCustom) return false;
    if(event.event == SeaderCustomEventViewExit) {
        popup_reset(seader->popup);
        seader_scene_plugin_settings_show_menu(
            seader,
            scene_manager_get_scene_state(seader->scene_manager, SeaderScenePluginSettings));
        return true;
    }
    if(event.event >= SeaderPluginCount) return false;

    SeaderPluginId plugin = event.event;
    scene_manager_set_scene_state(seader->scene_manager, SeaderScenePluginSettings, plugin);
    bool enabled = seader_plugin_settings_is_enabled(&seader->plugin_settings, plugin);
    if(enabled) {
        seader_plugin_settings_set(&seader->plugin_settings, plugin, false);
        if(plugin == SeaderPluginUhf) seader_uhf_session_end(seader);
        if(plugin == SeaderPluginWiegand) seader_wiegand_plugin_release(seader);
    } else {
        seader->read_error[0] = '\0';
        bool accepted =
            seader_plugin_probe(seader, plugin, seader->read_error, sizeof(seader->read_error));
        seader_plugin_settings_apply_enable(&seader->plugin_settings, plugin, true, accepted);
        if(!accepted) {
            seader_plugin_settings_save(&seader->plugin_settings);
            seader_scene_plugin_settings_reject(seader);
            return true;
        }
    }
    seader_plugin_settings_save(&seader->plugin_settings);
    seader_scene_plugin_settings_show_menu(seader, plugin);
    return true;
}

void seader_scene_plugin_settings_on_exit(void* context) {
    Seader* seader = context;
    popup_reset(seader->popup);
    if(seader->submenu) submenu_reset(seader->submenu);
}

