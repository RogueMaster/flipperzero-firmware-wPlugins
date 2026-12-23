#include "../trident_i.h"
#include <string.h>

typedef enum {
    Esp32ScanAll,
    Esp32ScanAp,
    Esp32ScanSta,
    Esp32Targets,
    Esp32Attacks,
    Esp32SniffDeauth,
    Esp32Sigmon,
    Esp32RemoteId,
    Esp32BleSpam,
    Esp32Wifi,
    Esp32Bluetooth,
    Esp32Tools,
    Esp32Gps,
    Esp32Device,
    Esp32Console,
} Esp32Index;

static void trident_scene_esp32_cb(void* context, uint32_t index) {
    TridentApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, index);
}

void trident_scene_esp32_on_enter(void* context) {
    TridentApp* app = context;
    Submenu* menu = app->submenu;

    trident_link_ensure(app);

    submenu_reset(menu);
    submenu_set_header(menu, "ESP32 - Wi-Fi / BT");

    submenu_add_item(menu, "Scan All (AP+STA)", Esp32ScanAll, trident_scene_esp32_cb, app);
    submenu_add_item(menu, "Scan APs", Esp32ScanAp, trident_scene_esp32_cb, app);
    submenu_add_item(menu, "Scan Stations", Esp32ScanSta, trident_scene_esp32_cb, app);
    submenu_add_item(menu, "Targets / Select", Esp32Targets, trident_scene_esp32_cb, app);
    submenu_add_item(menu, "Attacks", Esp32Attacks, trident_scene_esp32_cb, app);
    submenu_add_item(menu, "Sniff Deauth", Esp32SniffDeauth, trident_scene_esp32_cb, app);
    submenu_add_item(menu, "Channel Analyzer", Esp32Sigmon, trident_scene_esp32_cb, app);
    submenu_add_item(menu, "Drone Remote ID", Esp32RemoteId, trident_scene_esp32_cb, app);
    submenu_add_item(menu, "BLE Spam", Esp32BleSpam, trident_scene_esp32_cb, app);
    submenu_add_item(menu, "Wi-Fi (more)", Esp32Wifi, trident_scene_esp32_cb, app);
    submenu_add_item(menu, "Bluetooth (more)", Esp32Bluetooth, trident_scene_esp32_cb, app);
    submenu_add_item(menu, "Tools", Esp32Tools, trident_scene_esp32_cb, app);
    submenu_add_item(menu, "GPS / Wardrive", Esp32Gps, trident_scene_esp32_cb, app);
    submenu_add_item(menu, "Device", Esp32Device, trident_scene_esp32_cb, app);
    submenu_add_item(menu, "Console", Esp32Console, trident_scene_esp32_cb, app);

    submenu_set_selected_item(
        menu, scene_manager_get_scene_state(app->scene_manager, TridentSceneEsp32));

    view_dispatcher_switch_to_view(app->view_dispatcher, TridentViewSubmenu);
}

bool trident_scene_esp32_on_event(void* context, SceneManagerEvent event) {
    TridentApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeTick) {
        bool live = trident_link_is_live(app);
        submenu_set_header(app->submenu, live ? "ESP32 (LIVE)" : "ESP32 (idle)");
        return true;
    }

    if(event.type == SceneManagerEventTypeCustom) {
        scene_manager_set_scene_state(app->scene_manager, TridentSceneEsp32, event.event);
        consumed = true;
        switch(event.event) {
        case Esp32ScanAll:
            strncpy(app->stop_follow_up, MARAUDER_CMD_LIST_AP, sizeof(app->stop_follow_up) - 1);
            trident_launch(app, "Scan All", MARAUDER_CMD_SCAN_ALL, false);
            break;
        case Esp32ScanAp:
            strncpy(app->stop_follow_up, MARAUDER_CMD_LIST_AP, sizeof(app->stop_follow_up) - 1);
            trident_launch(app, "Scan APs", MARAUDER_CMD_SCAN_AP, false);
            break;
        case Esp32ScanSta:
            strncpy(app->stop_follow_up, MARAUDER_CMD_LIST_STA, sizeof(app->stop_follow_up) - 1);
            trident_launch(app, "Scan Stations", MARAUDER_CMD_SCAN_STA, false);
            break;
        case Esp32Targets:
            scene_manager_next_scene(app->scene_manager, TridentSceneTarget);
            break;
        case Esp32Attacks:
            scene_manager_next_scene(app->scene_manager, TridentSceneAttacks);
            break;
        case Esp32SniffDeauth:
            trident_launch(app, "Sniff Deauth", MARAUDER_CMD_SNIFF_DEAUTH, false);
            break;
        case Esp32Sigmon:
            trident_launch(app, "Channel Analyzer", MARAUDER_CMD_SIGMON, false);
            break;
        case Esp32RemoteId:
            scene_manager_next_scene(app->scene_manager, TridentSceneRemoteid);
            break;
        case Esp32BleSpam:
            scene_manager_next_scene(app->scene_manager, TridentSceneBlespam);
            break;
        case Esp32Wifi:
            scene_manager_next_scene(app->scene_manager, TridentSceneWifi);
            break;
        case Esp32Bluetooth:
            scene_manager_next_scene(app->scene_manager, TridentSceneBluetooth);
            break;
        case Esp32Tools:
            scene_manager_next_scene(app->scene_manager, TridentSceneTools);
            break;
        case Esp32Gps:
            scene_manager_next_scene(app->scene_manager, TridentSceneGps);
            break;
        case Esp32Device:
            scene_manager_next_scene(app->scene_manager, TridentSceneDevice);
            break;
        case Esp32Console:
            app->pending_cmd[0] = '\0';
            strncpy(app->pending_title, "Console", sizeof(app->pending_title) - 1);
            scene_manager_next_scene(app->scene_manager, TridentSceneConsole);
            break;
        default:
            consumed = false;
            break;
        }
    }
    return consumed;
}

void trident_scene_esp32_on_exit(void* context) {
    TridentApp* app = context;
    submenu_reset(app->submenu);
}
