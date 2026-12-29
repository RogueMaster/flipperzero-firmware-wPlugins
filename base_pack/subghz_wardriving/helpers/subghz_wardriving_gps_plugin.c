#include "subghz_wardriving_gps.h"

#include <loader/firmware_api/firmware_api.h>

#define TAG "SubGhzWarDrivingGPS"

#define PLUGIN_APP_ID "subghz_plugin_gps"
#define PLUGIN_PATH   APP_ASSETS_PATH("plugins/" PLUGIN_APP_ID ".fal")

// The plugin with its stream and its thread. An allocation that does not fit reboots the Flipper
#define PLUGIN_BLOCK (4 * 1024)
#define PLUGIN_HEAP  (10 * 1024)

static SubGhzGPS*
    subghz_gps_plugin_start(SubGhzGpsProtocol protocol, uint32_t baudrate, SubGhzGpsPins pins) {
    if((memmgr_heap_get_max_free_block() < PLUGIN_BLOCK) ||
       (memmgr_get_free_heap() < PLUGIN_HEAP)) {
        FURI_LOG_E(TAG, "Not enough free heap");
        return NULL;
    }

    PluginManager* plugin =
        plugin_manager_alloc(PLUGIN_APP_ID, SUBGHZ_GPS_PLUGIN_VERSION, firmware_api_interface);
    if(plugin_manager_load_single(plugin, PLUGIN_PATH) != PluginManagerErrorNone) {
        plugin_manager_free(plugin);
        return NULL;
    }
    SubGhzGpsInit init = plugin_manager_get_ep(plugin, 0);

    SubGhzGPS* subghz_gps = malloc(sizeof(SubGhzGPS));
    subghz_gps->plugin = plugin;
    subghz_gps->protocol = protocol;
    subghz_gps->baudrate = baudrate;
    subghz_gps->pins = pins;
    subghz_gps->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    subghz_gps_facts_reset(&subghz_gps->facts, furi_get_tick());
    init(subghz_gps);
    return subghz_gps;
}

void subghz_gps_stop(SubGhzGPS* subghz_gps) {
    if(!subghz_gps) return;
    subghz_gps->deinit(subghz_gps);
    if(subghz_gps->plugin) plugin_manager_free(subghz_gps->plugin);
    furi_mutex_free(subghz_gps->mutex);
    free(subghz_gps);
}

SubGhzGPS* subghz_gps_apply(
    SubGhzGPS* current,
    SubGhzGpsProtocol protocol,
    uint32_t baudrate,
    SubGhzGpsPins pins) {
    const bool wired = subghz_gps_is_wired(protocol);
    if(current && (current->protocol == protocol) &&
       (!wired || ((current->baudrate == baudrate) && (current->pins == pins)))) {
        return current;
    }

    subghz_gps_stop(current);
    if(protocol == SubGhzGpsProtocolOff) return NULL;
    return wired ? subghz_gps_plugin_start(protocol, baudrate, pins) : subghz_gps_rpc_start();
}
