#include "../subghz_wardriving_i.h"
#include <lib/toolbox/value_index.h>

static void subghz_scene_gps_next_baudrate(SubGhz* subghz) {
    const size_t next =
        value_index_uint32(
            subghz->last_settings->gps_baudrate, subghz_gps_baudrates, SUBGHZ_GPS_BAUDRATE_COUNT) +
        1;
    subghz->last_settings->gps_baudrate = subghz_gps_baudrates[next % SUBGHZ_GPS_BAUDRATE_COUNT];
    subghz_settings_save(subghz);
    subghz_gps_reload(subghz);
}

void subghz_scene_gps_on_enter(void* context) {
    SubGhz* subghz = context;
    subghz_panel_set_gps(subghz, subghz_panel_open(subghz->panel, subghz_screen_gps));
    subghz_panel_unlock(subghz->panel);

    // The settings may have stopped RX for their memory, and they are closed now
    if((subghz->state_notifications == SubGhzNotificationStateIDLE) &&
       scene_manager_has_previous_scene(subghz->scene_manager, SubGhzSceneReceiver)) {
        subghz_rx_restart(subghz);
    }
    view_dispatcher_switch_to_view(subghz->view_dispatcher, SubGhzViewIdPanel);
}

bool subghz_scene_gps_on_event(void* context, SceneManagerEvent event) {
    SubGhz* subghz = context;
    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == SUBGHZ_PANEL_KEY(InputKeyOk, InputTypeShort)) {
            scene_manager_next_scene(subghz->scene_manager, SubGhzSceneGpsSettings);
            return true;
        } else if(event.event == SUBGHZ_PANEL_KEY(InputKeyRight, InputTypeShort)) {
            if(subghz_gps_get_report(subghz).state == SubGhzGpsStateUnreadable) {
                subghz_scene_gps_next_baudrate(subghz);
            }
            return true;
        }
    } else if(event.type == SceneManagerEventTypeTick) {
        subghz_panel_set_gps(subghz, subghz_panel_lock(subghz->panel));
        subghz_panel_unlock(subghz->panel);
    }
    return false;
}

void subghz_scene_gps_on_exit(void* context) {
    UNUSED(context);
}
