// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
// flipper-doom: the RAM build's (fap_ram) wadconv_ensure. The app checks that
// FZDOOM.WAD is there and current (wadconv_current, the FZVER lump); if not,
// it loads the converter plugin (wadconv_plugin.c: its screen and the
// converter), which makes it from the player's doom1.wad, and lets the plugin
// go again before the game: the app itself holds only this.

#include <dialogs/dialogs.h>
#include <flipper_application/plugins/plugin_manager.h>
#include <loader/firmware_api/firmware_api.h>

#include "../../conv/fzconv.h"
#include "fzwad.h"
#include "wadconv.h"

bool wadconv_current(Storage* storage) {
    uint8_t version[4];
    return fzwad_read_lump(storage, "FZVER", version, 4) &&
           (version[0] | version[1] << 8 | version[2] << 16 | (uint32_t)version[3] << 24) ==
               FZCONV_VERSION;
}

bool wadconv_ensure(Storage* storage, Gui* gui) {
    if(wadconv_current(storage)) return true;

    bool ok = false;
    PluginManager* plugins =
        plugin_manager_alloc(WADCONV_PLUGIN_APPID, WADCONV_PLUGIN_API, firmware_api_interface);
    if(plugin_manager_load_single(plugins, WADCONV_PLUGIN_PATH) == PluginManagerErrorNone) {
        const WadconvPluginApi* api = plugin_manager_get_ep(plugins, 0);
        ok = api->make(storage, gui);
    } else {
        DialogsApp* dialogs = furi_record_open(RECORD_DIALOGS);
        DialogMessage* message = dialog_message_alloc();
        dialog_message_set_header(message, "Converter missing", 64, 2, AlignCenter, AlignTop);
        dialog_message_set_text(
            message,
            "Reinstall the app\n(plugins/real_doom_conv.fal)",
            64,
            32,
            AlignCenter,
            AlignCenter);
        dialog_message_set_buttons(message, "Exit", NULL, NULL);
        dialog_message_show(dialogs, message);
        dialog_message_free(message);
        furi_record_close(RECORD_DIALOGS);
    }
    plugin_manager_free(plugins);
    return ok;
}
