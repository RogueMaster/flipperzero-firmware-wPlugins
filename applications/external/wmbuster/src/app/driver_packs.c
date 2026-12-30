#include "driver_packs.h"
#include "wmbus_app_i.h"
#include "../drivers/packs/packs.h"

#include <flipper_application/plugins/plugin_manager.h>
#include <loader/firmware_api/firmware_api.h>
#include <stdio.h>

/* What loading the largest pack takes at its peak, relocation tables and file
 * buffer included, for about 75 ms. Measured: bmeters 24056 bytes, misc 23232,
 * the others less; once loaded they hold 14.3 to 19.0 KB. */
#define PACK_HEAP  24320
/* Its largest single block: the code, 11.9 KB in bmeters. */
#define PACK_BLOCK (12 * 1024)

static PluginManager* s_manager;
static WmbusPackId s_id;
static const WmbusDriverApi* volatile s_api;
/* Free heap without the pack, while one is being loaded or freed; else 0. */
static volatile size_t s_base;
static size_t s_held; /* what the loaded pack took */

void driver_packs_close(void) {
    if(!s_manager) return;
    if(s_api) s_base = memmgr_get_free_heap() + s_held;
    s_api = NULL;
    plugin_manager_free(s_manager);
    s_manager = NULL;
    s_base = 0;
}

DriverPackResult driver_packs_open(uint16_t manuf) {
    const WmbusPackId id = wmbus_pack_of(manuf);
    if(s_api && s_id == id) return DriverPackOk;
    driver_packs_close();
    if(!wmbus_heap_has_split(PACK_HEAP, PACK_BLOCK)) return DriverPackNoMemory;

    char path[64];
    snprintf(path, sizeof(path), APP_ASSETS_PATH("plugins/wmbuster_%s.fal"), wmbus_pack_name(id));
    s_base = memmgr_get_free_heap();
    s_manager = plugin_manager_alloc(
        WMBUS_DRIVER_API_APPID, WMBUS_DRIVER_API_VERSION, firmware_api_interface);
    if(plugin_manager_load_single(s_manager, path) != PluginManagerErrorNone) {
        driver_packs_close();
        return DriverPackMissing;
    }
    s_id = id;
    const size_t free_now = memmgr_get_free_heap();
    s_held = s_base > free_now ? s_base - free_now : 0;
    s_api = plugin_manager_get_ep(s_manager, 0);
    return DriverPackOk;
}

const WmbusDriverApi* driver_packs_api(void) {
    return s_api;
}

size_t driver_packs_pending_heap(void) {
    if(s_api) return 0;
    /* Half loaded: what it has taken already is not to be set aside again, or a
     * packet that comes now finds no room for its row. */
    const size_t base = s_base, free_now = memmgr_get_free_heap();
    const size_t taken = base > free_now ? base - free_now : 0;
    return taken < PACK_HEAP ? PACK_HEAP - taken : 0;
}
