/*
 * 5Ghost WiFi Lab — Dynamic RGB Pro Settings / Custom Colors / Hex / Live Showcase Plugin
 * Loaded on-demand via PluginManager from APP_ASSETS_PATH("plugins/5ghost_plugin_rgb.fal").
 * Resolves only firmware_api_interface and talks to host via G5PluginHost.
 */
#include <furi.h>
#include <flipper_application/flipper_application.h>
#include <gui/modules/byte_input.h>
#include <gui/modules/submenu.h>
#include <gui/modules/variable_item_list.h>
#include <gui/view.h>
#include <storage/storage.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../g5_plugin_api.h"
#include "about_bitmaps.h"

typedef struct {
    const G5PluginHost* host;
    View* about_view;
    G5RgbUserConfig rgb_cfg;
    bool rgb_dirty;
    uint8_t rgb_edit_slot;
    uint8_t rgb_hex_store[3];
    uint8_t rgb_show_id;
    char rgb_slot_labels[G5_RGB_SLOT_COUNT][G5_RGB_LABEL_BUF_MIN];
} G5RgbPluginApp;

enum {
    RgbSettingTheme = 0,
    RgbSettingBrightness = 1,
    RgbSettingActionFx = 2,
    RgbSettingReactive = 3,
    RgbSettingFlipperLed = 4,
    RgbSettingCustomColors = 5,
    RgbSettingLiveShowcase = 6,
    RgbSettingPreviewDemo = 7,
};

enum {
    RgbColorRowIdle = G5_RGB_SLOT_IDLE,
    RgbColorRowScan = G5_RGB_SLOT_SCAN,
    RgbColorRowAttack = G5_RGB_SLOT_ATTACK,
    RgbColorRowReset = G5_RGB_SLOT_COUNT,
};

static void rgb_plugin_sync_host_cfg(G5RgbPluginApp* p) {
    if(!p || !p->host || !p->host->rgb_set_cfg) return;
    p->host->rgb_set_cfg(p->host->app_ctx, &p->rgb_cfg);
}

static bool rgb_plugin_save(G5RgbPluginApp* p) {
    if(!p || !p->host) return false;
    char buf[G5_RGB_TEXT_BUF_MIN];
    size_t len = 0;
    if(!g5_rgb_config_serialize(&p->rgb_cfg, buf, sizeof(buf), &len) || len == 0) {
        return false;
    }
    Storage* storage = furi_record_open(RECORD_STORAGE);
    if(p->host->ensure_data_dir) p->host->ensure_data_dir(storage);
    File* file = storage_file_alloc(storage);
    bool ok = false;
    if(storage_file_open(file, G5_RGB_CONFIG_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        ok = storage_file_write(file, buf, len) == len;
        storage_file_close(file);
    }
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    p->rgb_dirty = false;
    return ok;
}

static void rgb_plugin_send_show(G5RgbPluginApp* p, uint8_t show_id) {
    if(!p || !p->host) return;
    const G5PluginHost* h = p->host;
    if(show_id == G5_RGB_SHOW_OFF) {
        h->rgb_set_show_active(h->app_ctx, false);
    }
    if(h->uart_port_busy(h->app_ctx)) return;
    if(!h->fw_is_official(h->app_ctx) || !h->fw_has_cap(h->app_ctx, G5_RGB_PRO_CAP_CHAR)) return;
    char cmd[G5_RGB_CMD_BUF_MIN];
    if(!g5_rgb_format_show_cmd(show_id, cmd, sizeof(cmd))) return;
    h->uart_send(h->app_ctx, cmd, strlen(cmd));
    h->rgb_set_show_active(h->app_ctx, show_id != G5_RGB_SHOW_OFF);
}

static void rgb_plugin_flipper_led_show(G5RgbPluginApp* p, uint8_t show_id) {
    if(!p || !p->host) return;
    const G5PluginHost* h = p->host;
    if(show_id == G5_RGB_SHOW_OFF || !h->rgb_flipper_led_allowed(&p->rgb_cfg)) {
        h->led_reset(h->app_ctx);
        return;
    }
    const G5FlipperLedState st = g5_rgb_flipper_state_for_show(show_id);
    if(st == G5_FLED_OFF) {
        h->led_reset(h->app_ctx);
        return;
    }
    h->led_set_state(h->app_ctx, (uint8_t)st, (show_id == G5_RGB_SHOW_EAPOL_WIN) ? 4u : 0u);
}

static void rgb_plugin_send_fx_preview(G5RgbPluginApp* p) {
    const G5PluginHost* h = p->host;
    if(h->uart_port_busy(h->app_ctx) || !h->fw_is_official(h->app_ctx) ||
       !h->fw_has_cap(h->app_ctx, G5_RGB_PRO_CAP_CHAR))
        return;
    char cmd[G5_RGB_CMD_BUF_MIN];
    int n = snprintf(cmd, sizeof(cmd), "RGBFX %u\n", (unsigned)p->rgb_cfg.action_fx);
    if(n > 0 && (size_t)n < sizeof(cmd)) h->uart_send(h->app_ctx, cmd, (size_t)n);
}

static void rgb_plugin_send_slot_cmd(G5RgbPluginApp* p, uint8_t slot) {
    const G5PluginHost* h = p->host;
    char cmd[G5_RGB_CMD_BUF_MIN];
    int n;
    if(p->rgb_cfg.slot_auto[slot]) {
        n = snprintf(cmd, sizeof(cmd), "RGBCOL %u AUTO\n", (unsigned)slot);
    } else {
        const G5RgbColor c = p->rgb_cfg.slot_color[slot];
        n = snprintf(
            cmd,
            sizeof(cmd),
            "RGBCOL %u %02X%02X%02X\n",
            (unsigned)slot,
            (unsigned)c.r,
            (unsigned)c.g,
            (unsigned)c.b);
    }
    if(n > 0 && (size_t)n < sizeof(cmd)) h->uart_send(h->app_ctx, cmd, (size_t)n);
}

static void rgb_plugin_send_slot_preview(G5RgbPluginApp* p, uint8_t slot) {
    const G5PluginHost* h = p->host;
    if(slot >= G5_RGB_SLOT_COUNT || h->uart_port_busy(h->app_ctx) ||
       !h->fw_is_official(h->app_ctx) || !h->fw_has_cap(h->app_ctx, G5_RGB_PRO_CAP_CHAR))
        return;
    rgb_plugin_send_slot_cmd(p, slot);
    if(p->rgb_cfg.theme == G5_RGB_THEME_STEALTH) return;
    if(slot == G5_RGB_SLOT_SCAN) {
        rgb_plugin_send_show(p, G5_RGB_SHOW_SCAN_2G);
    } else if(slot == G5_RGB_SLOT_ATTACK) {
        rgb_plugin_send_show(p, G5_RGB_SHOW_DEAUTH_MULTI);
    } else if(h->rgb_get_show_active(h->app_ctx)) {
        rgb_plugin_send_show(p, G5_RGB_SHOW_OFF);
    }
}

static void rgb_plugin_send_all_slots_preview(G5RgbPluginApp* p) {
    const G5PluginHost* h = p->host;
    if(h->uart_port_busy(h->app_ctx) || !h->fw_is_official(h->app_ctx) ||
       !h->fw_has_cap(h->app_ctx, G5_RGB_PRO_CAP_CHAR))
        return;
    for(uint8_t slot = 0; slot < (uint8_t)G5_RGB_SLOT_COUNT; slot++) {
        if(slot > 0) furi_delay_ms(5);
        rgb_plugin_send_slot_cmd(p, slot);
    }
    if(h->rgb_get_show_active(h->app_ctx)) {
        furi_delay_ms(5);
        rgb_plugin_send_show(p, G5_RGB_SHOW_OFF);
    }
}

static void rgb_plugin_send_demo(G5RgbPluginApp* p) {
    const G5PluginHost* h = p->host;
    if(h->uart_port_busy(h->app_ctx) || !h->fw_is_official(h->app_ctx) ||
       !h->fw_has_cap(h->app_ctx, G5_RGB_CAP_CHAR))
        return;
    h->rgb_set_show_active(h->app_ctx, false);
    h->uart_send(h->app_ctx, "RGBDEMO\n", 8);
}

static void rgb_theme_change_cb(VariableItem* item) {
    G5RgbPluginApp* p = variable_item_get_context(item);
    const G5PluginHost* h = p->host;
    uint8_t idx = variable_item_get_current_value_index(item);
    if(idx >= G5_RGB_THEME_COUNT) idx = G5_RGB_THEME_GHOST;
    p->rgb_cfg.theme = idx;
    p->rgb_dirty = true;
    rgb_plugin_sync_host_cfg(p);
    variable_item_set_current_value_text(item, g5_rgb_theme_label(idx));
    h->rgb_send_preview(h->app_ctx);
    if(!h->rgb_flipper_led_allowed(&p->rgb_cfg)) {
        h->led_reset(h->app_ctx);
    } else {
        h->led_set_state(h->app_ctx, (uint8_t)G5_FLED_IDLE, 0u);
    }
}

static void rgb_bright_change_cb(VariableItem* item) {
    G5RgbPluginApp* p = variable_item_get_context(item);
    const G5PluginHost* h = p->host;
    uint8_t idx = variable_item_get_current_value_index(item);
    if(idx >= G5_RGB_BRI_COUNT) idx = G5_RGB_BRI_50;
    p->rgb_cfg.bright = idx;
    p->rgb_dirty = true;
    rgb_plugin_sync_host_cfg(p);
    variable_item_set_current_value_text(item, g5_rgb_bright_label(idx));
    h->rgb_send_preview(h->app_ctx);
    h->led_set_state(h->app_ctx, (uint8_t)G5_FLED_IDLE, 0u);
}

static void rgb_action_fx_change_cb(VariableItem* item) {
    G5RgbPluginApp* p = variable_item_get_context(item);
    const G5PluginHost* h = p->host;
    uint8_t idx = variable_item_get_current_value_index(item);
    if(idx >= G5_RGB_FX_COUNT) idx = G5_RGB_FX_SEMANTIC;
    p->rgb_cfg.action_fx = idx;
    p->rgb_dirty = true;
    rgb_plugin_sync_host_cfg(p);
    variable_item_set_current_value_text(item, g5_rgb_action_fx_label(idx));
    rgb_plugin_send_fx_preview(p);
    h->led_set_state(h->app_ctx, (uint8_t)G5_FLED_IDLE, 0u);
}

static void rgb_reactive_change_cb(VariableItem* item) {
    G5RgbPluginApp* p = variable_item_get_context(item);
    const G5PluginHost* h = p->host;
    uint8_t idx = variable_item_get_current_value_index(item);
    if(idx >= G5_RGB_REACTIVE_COUNT) idx = G5_RGB_REACTIVE_ON;
    p->rgb_cfg.reactive = idx;
    p->rgb_dirty = true;
    rgb_plugin_sync_host_cfg(p);
    variable_item_set_current_value_text(item, g5_rgb_reactive_label(idx));
    h->rgb_send_preview(h->app_ctx);
}

static void rgb_flipper_led_change_cb(VariableItem* item) {
    G5RgbPluginApp* p = variable_item_get_context(item);
    const G5PluginHost* h = p->host;
    uint8_t idx = variable_item_get_current_value_index(item);
    if(idx >= G5_RGB_FLIPPER_LED_COUNT) idx = G5_RGB_FLIPPER_LED_SYNC;
    p->rgb_cfg.flipper_led = idx;
    p->rgb_dirty = true;
    rgb_plugin_sync_host_cfg(p);
    variable_item_set_current_value_text(item, g5_rgb_flipper_led_label(idx));
    if(!h->rgb_flipper_led_allowed(&p->rgb_cfg)) {
        h->led_reset(h->app_ctx);
    } else {
        h->led_set_state(h->app_ctx, (uint8_t)G5_FLED_IDLE, 0u);
    }
}

static void rgb_settings_enter_cb(void* context, uint32_t index) {
    G5RgbPluginApp* p = context;
    const G5PluginHost* h = p->host;
    if(index == RgbSettingCustomColors) {
        h->rgb_set_scene_state(h->app_ctx, G5_RGB_SCENE_SETTINGS, index);
        h->rgb_set_scene_state(h->app_ctx, G5_RGB_SCENE_COLORS, 0);
        view_dispatcher_send_custom_event(h->view_dispatcher, G5_EVT_RGB_OPEN_COLORS);
    } else if(index == RgbSettingLiveShowcase) {
        h->rgb_set_scene_state(h->app_ctx, G5_RGB_SCENE_SETTINGS, index);
        view_dispatcher_send_custom_event(h->view_dispatcher, G5_EVT_RGB_OPEN_SHOWCASE);
    } else if(index == RgbSettingPreviewDemo) {
        rgb_plugin_send_demo(p);
        h->led_event(h->app_ctx, (uint8_t)G5_FLED_EVT_HS_COMPLETE);
        h->led_set_state(h->app_ctx, (uint8_t)G5_FLED_IDLE, 0u);
    }
}

static void rgb_settings_scene_on_enter(G5RgbPluginApp* p) {
    const G5PluginHost* h = p->host;
    h->rgb_get_cfg(h->app_ctx, &p->rgb_cfg);
    if(!h->rgb_cfg_is_valid(&p->rgb_cfg)) {
        h->rgb_default_cfg(&p->rgb_cfg);
        rgb_plugin_sync_host_cfg(p);
    }
    VariableItem* item;
    variable_item_list_reset(h->variable_list);

    item = variable_item_list_add(
        h->variable_list, "Theme", G5_RGB_THEME_COUNT, rgb_theme_change_cb, p);
    variable_item_set_current_value_index(item, p->rgb_cfg.theme);
    variable_item_set_current_value_text(item, g5_rgb_theme_label(p->rgb_cfg.theme));

    item = variable_item_list_add(
        h->variable_list, "Brightness", G5_RGB_BRI_COUNT, rgb_bright_change_cb, p);
    variable_item_set_current_value_index(item, p->rgb_cfg.bright);
    variable_item_set_current_value_text(item, g5_rgb_bright_label(p->rgb_cfg.bright));

    item = variable_item_list_add(
        h->variable_list, "Action FX", G5_RGB_FX_COUNT, rgb_action_fx_change_cb, p);
    variable_item_set_current_value_index(item, p->rgb_cfg.action_fx);
    variable_item_set_current_value_text(item, g5_rgb_action_fx_label(p->rgb_cfg.action_fx));

    item = variable_item_list_add(
        h->variable_list, "Reactive", G5_RGB_REACTIVE_COUNT, rgb_reactive_change_cb, p);
    variable_item_set_current_value_index(item, p->rgb_cfg.reactive);
    variable_item_set_current_value_text(item, g5_rgb_reactive_label(p->rgb_cfg.reactive));

    item = variable_item_list_add(
        h->variable_list, "Flipper LED", G5_RGB_FLIPPER_LED_COUNT, rgb_flipper_led_change_cb, p);
    variable_item_set_current_value_index(item, p->rgb_cfg.flipper_led);
    variable_item_set_current_value_text(item, g5_rgb_flipper_led_label(p->rgb_cfg.flipper_led));

    item = variable_item_list_add(h->variable_list, "Custom Colors", 1, NULL, p);
    variable_item_set_current_value_text(item, ">");

    item = variable_item_list_add(h->variable_list, "Live Showcase", 1, NULL, p);
    variable_item_set_current_value_text(item, ">");

    item = variable_item_list_add(h->variable_list, "Preview", 1, NULL, p);
    variable_item_set_current_value_text(item, "Demo");

    variable_item_list_set_enter_callback(h->variable_list, rgb_settings_enter_cb, p);
    variable_item_list_set_selected_item(
        h->variable_list, h->rgb_get_scene_state(h->app_ctx, G5_RGB_SCENE_SETTINGS));
    view_dispatcher_switch_to_view(h->view_dispatcher, h->shared_view_ids[G5_SHARED_VIEW_VARLIST]);
}

static bool rgb_settings_scene_on_event(G5RgbPluginApp* p, SceneManagerEvent event) {
    const G5PluginHost* h = p->host;
    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == G5_EVT_RGB_OPEN_COLORS) {
            h->rgb_next_scene(h->app_ctx, G5_RGB_SCENE_COLORS);
            return true;
        }
        if(event.event == G5_EVT_RGB_OPEN_SHOWCASE) {
            h->rgb_next_scene(h->app_ctx, G5_RGB_SCENE_SHOWCASE);
            return true;
        }
    }
    return false;
}

static void rgb_settings_scene_on_exit(G5RgbPluginApp* p) {
    const G5PluginHost* h = p->host;
    if(p->rgb_dirty) {
        rgb_plugin_save(p);
    }
    h->led_reset(h->app_ctx);
    variable_item_list_reset(h->variable_list);
}

static void rgb_slot_apply_change(VariableItem* item, uint8_t slot) {
    G5RgbPluginApp* p = variable_item_get_context(item);
    if(!p || slot >= G5_RGB_SLOT_COUNT) return;
    const G5PluginHost* h = p->host;
    uint8_t idx = variable_item_get_current_value_index(item);
    if(slot == G5_RGB_SLOT_IDLE) {
        if(idx >= G5_RGB_PRESET_COUNT) idx = 0;
        const G5RgbPreset* pr = g5_rgb_preset_get(idx);
        if(!pr) return;
        p->rgb_cfg.slot_auto[slot] = false;
        p->rgb_cfg.slot_color[slot] = pr->rgb;
    } else {
        if(idx == 0) {
            p->rgb_cfg.slot_auto[slot] = true;
        } else {
            uint8_t pi = (uint8_t)(idx - 1u);
            if(pi >= G5_RGB_PRESET_COUNT) pi = 0;
            const G5RgbPreset* pr = g5_rgb_preset_get(pi);
            if(!pr) return;
            p->rgb_cfg.slot_auto[slot] = false;
            p->rgb_cfg.slot_color[slot] = pr->rgb;
        }
    }
    p->rgb_dirty = true;
    rgb_plugin_sync_host_cfg(p);
    if(g5_rgb_format_slot_label(
           &p->rgb_cfg, slot, p->rgb_slot_labels[slot], sizeof(p->rgb_slot_labels[slot]))) {
        variable_item_set_current_value_text(item, p->rgb_slot_labels[slot]);
    }
    rgb_plugin_send_slot_preview(p, slot);
    h->led_slot_preview(h->app_ctx, slot);
}

static void rgb_slot_idle_change_cb(VariableItem* item) {
    rgb_slot_apply_change(item, G5_RGB_SLOT_IDLE);
}

static void rgb_slot_scan_change_cb(VariableItem* item) {
    rgb_slot_apply_change(item, G5_RGB_SLOT_SCAN);
}

static void rgb_slot_attack_change_cb(VariableItem* item) {
    rgb_slot_apply_change(item, G5_RGB_SLOT_ATTACK);
}

static void rgb_colors_enter_cb(void* context, uint32_t index) {
    G5RgbPluginApp* p = context;
    const G5PluginHost* h = p->host;
    if(index < G5_RGB_SLOT_COUNT) {
        p->rgb_edit_slot = (uint8_t)index;
        h->rgb_set_scene_state(h->app_ctx, G5_RGB_SCENE_COLORS, index);
        view_dispatcher_send_custom_event(h->view_dispatcher, G5_EVT_RGB_OPEN_HEX);
    } else if(index == RgbColorRowReset) {
        h->rgb_set_scene_state(h->app_ctx, G5_RGB_SCENE_COLORS, index);
        view_dispatcher_send_custom_event(h->view_dispatcher, G5_EVT_RGB_RESET_COLORS);
    }
}

static void rgb_colors_build(G5RgbPluginApp* p) {
    static const VariableItemChangeCallback kSlotChangeCbs[G5_RGB_SLOT_COUNT] = {
        rgb_slot_idle_change_cb,
        rgb_slot_scan_change_cb,
        rgb_slot_attack_change_cb,
    };
    const G5PluginHost* h = p->host;
    h->rgb_get_cfg(h->app_ctx, &p->rgb_cfg);
    if(!h->rgb_cfg_is_valid(&p->rgb_cfg)) {
        h->rgb_default_cfg(&p->rgb_cfg);
        rgb_plugin_sync_host_cfg(p);
    }
    variable_item_list_reset(h->variable_list);

    for(uint8_t slot = 0; slot < (uint8_t)G5_RGB_SLOT_COUNT; slot++) {
        const uint8_t values_count =
            (slot == G5_RGB_SLOT_IDLE) ? G5_RGB_PRESET_COUNT : (uint8_t)(G5_RGB_PRESET_COUNT + 1u);
        VariableItem* item = variable_item_list_add(
            h->variable_list, g5_rgb_slot_label(slot), values_count, kSlotChangeCbs[slot], p);
        uint8_t sel_idx = 0;
        if(slot == G5_RGB_SLOT_IDLE) {
            const int pi = g5_rgb_preset_find(p->rgb_cfg.slot_color[slot]);
            sel_idx = (pi >= 0) ? (uint8_t)pi : 0u;
        } else if(p->rgb_cfg.slot_auto[slot]) {
            sel_idx = 0u;
        } else {
            const int pi = g5_rgb_preset_find(p->rgb_cfg.slot_color[slot]);
            sel_idx = (pi >= 0) ? (uint8_t)(pi + 1) : 1u;
        }
        variable_item_set_current_value_index(item, sel_idx);
        if(!g5_rgb_format_slot_label(
               &p->rgb_cfg, slot, p->rgb_slot_labels[slot], sizeof(p->rgb_slot_labels[slot]))) {
            snprintf(p->rgb_slot_labels[slot], sizeof(p->rgb_slot_labels[slot]), "?");
        }
        variable_item_set_current_value_text(item, p->rgb_slot_labels[slot]);
    }

    VariableItem* reset_item =
        variable_item_list_add(h->variable_list, "Reset Colors", 1, NULL, p);
    variable_item_set_current_value_text(reset_item, "Default");

    variable_item_list_set_enter_callback(h->variable_list, rgb_colors_enter_cb, p);
    variable_item_list_set_selected_item(
        h->variable_list, h->rgb_get_scene_state(h->app_ctx, G5_RGB_SCENE_COLORS));
    view_dispatcher_switch_to_view(h->view_dispatcher, h->shared_view_ids[G5_SHARED_VIEW_VARLIST]);
}

static void rgb_colors_scene_on_enter(G5RgbPluginApp* p) {
    rgb_colors_build(p);
}

static bool rgb_colors_scene_on_event(G5RgbPluginApp* p, SceneManagerEvent event) {
    const G5PluginHost* h = p->host;
    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == G5_EVT_RGB_OPEN_HEX) {
            h->rgb_next_scene(h->app_ctx, G5_RGB_SCENE_HEX);
            return true;
        }
        if(event.event == G5_EVT_RGB_RESET_COLORS) {
            G5RgbUserConfig def;
            h->rgb_default_cfg(&def);
            for(uint8_t slot = 0; slot < (uint8_t)G5_RGB_SLOT_COUNT; slot++) {
                p->rgb_cfg.slot_auto[slot] = def.slot_auto[slot];
                p->rgb_cfg.slot_color[slot] = def.slot_color[slot];
            }
            p->rgb_dirty = true;
            rgb_plugin_sync_host_cfg(p);
            rgb_plugin_send_all_slots_preview(p);
            h->led_slot_preview(h->app_ctx, G5_RGB_SLOT_IDLE);
            rgb_colors_build(p);
            return true;
        }
    }
    return false;
}

static void rgb_colors_scene_on_exit(G5RgbPluginApp* p) {
    const G5PluginHost* h = p->host;
    h->rgb_stop_show_if_active(h->app_ctx);
    if(p->rgb_dirty) {
        rgb_plugin_save(p);
    }
    h->led_reset(h->app_ctx);
    variable_item_list_reset(h->variable_list);
}

static void rgb_color_hex_byte_input_callback(void* context) {
    G5RgbPluginApp* p = context;
    view_dispatcher_send_custom_event(p->host->view_dispatcher, G5_EVT_RGB_HEX_SAVE);
}

static void rgb_color_hex_scene_on_enter(G5RgbPluginApp* p) {
    static const char* const kSlotHexHeaders[G5_RGB_SLOT_COUNT] = {
        "Idle/Custom #RRGGBB",
        "Scan Color #RRGGBB",
        "Attack Color #RRGGBB",
    };
    static const G5RgbColor kSlotDefaultHex[G5_RGB_SLOT_COUNT] = {
        {G5_RGB_DEFAULT_CUSTOM_R, G5_RGB_DEFAULT_CUSTOM_G, G5_RGB_DEFAULT_CUSTOM_B},
        {0x00u, 0xE6u, 0x5Au},
        {0xFFu, 0x14u, 0x28u},
    };
    const G5PluginHost* h = p->host;
    uint8_t slot = p->rgb_edit_slot;
    if(slot >= G5_RGB_SLOT_COUNT) {
        slot = G5_RGB_SLOT_IDLE;
        p->rgb_edit_slot = slot;
    }
    const G5RgbColor seed = p->rgb_cfg.slot_auto[slot] ? kSlotDefaultHex[slot] :
                                                         p->rgb_cfg.slot_color[slot];
    p->rgb_hex_store[0] = seed.r;
    p->rgb_hex_store[1] = seed.g;
    p->rgb_hex_store[2] = seed.b;

    byte_input_set_header_text(h->byte_input, kSlotHexHeaders[slot]);
    byte_input_set_result_callback(
        h->byte_input, rgb_color_hex_byte_input_callback, NULL, p, p->rgb_hex_store, 3);
    view_dispatcher_switch_to_view(
        h->view_dispatcher, h->shared_view_ids[G5_SHARED_VIEW_BYTE_INPUT]);
}

static bool rgb_color_hex_scene_on_event(G5RgbPluginApp* p, SceneManagerEvent event) {
    const G5PluginHost* h = p->host;
    if(event.type == SceneManagerEventTypeCustom && event.event == G5_EVT_RGB_HEX_SAVE) {
        const uint8_t slot = (p->rgb_edit_slot < G5_RGB_SLOT_COUNT) ? p->rgb_edit_slot :
                                                                      G5_RGB_SLOT_IDLE;
        p->rgb_cfg.slot_auto[slot] = false;
        p->rgb_cfg.slot_color[slot].r = p->rgb_hex_store[0];
        p->rgb_cfg.slot_color[slot].g = p->rgb_hex_store[1];
        p->rgb_cfg.slot_color[slot].b = p->rgb_hex_store[2];
        p->rgb_dirty = true;
        rgb_plugin_sync_host_cfg(p);
        rgb_plugin_send_slot_preview(p, slot);
        h->prev_scene(h->app_ctx);
        h->led_slot_preview(h->app_ctx, slot);
        return true;
    }
    return false;
}

static void rgb_color_hex_scene_on_exit(G5RgbPluginApp* p) {
    const G5PluginHost* h = p->host;
    byte_input_set_result_callback(h->byte_input, NULL, NULL, NULL, NULL, 0);
    byte_input_set_header_text(h->byte_input, h->empty_str);
    h->led_reset(h->app_ctx);
}

static void rgb_showcase_cb(void* context, uint32_t index) {
    G5RgbPluginApp* p = context;
    const G5PluginHost* h = p->host;
    if(index >= G5_RGB_SHOW_COUNT) return;
    p->rgb_show_id = (uint8_t)index;
    h->rgb_set_scene_state(h->app_ctx, G5_RGB_SCENE_SHOWCASE, index);
    rgb_plugin_send_show(p, (uint8_t)index);
    rgb_plugin_flipper_led_show(p, (uint8_t)index);
}

static void rgb_showcase_scene_on_enter(G5RgbPluginApp* p) {
    static const uint8_t kShowOrder[G5_RGB_SHOW_COUNT] = {
        G5_RGB_SHOW_AUTO_TOUR,
        G5_RGB_SHOW_IDLE,
        G5_RGB_SHOW_SCAN_2G,
        G5_RGB_SHOW_SCAN_5G,
        G5_RGB_SHOW_DEAUTH_MULTI,
        G5_RGB_SHOW_BEACON_SPAM,
        G5_RGB_SHOW_EVIL_PORTAL,
        G5_RGB_SHOW_EAPOL_WIN,
        G5_RGB_SHOW_BADBLE_TYPE,
        G5_RGB_SHOW_OFF,
    };
    const G5PluginHost* h = p->host;
    submenu_reset(h->submenu);
    submenu_set_header(h->submenu, "Live Showcase");
    for(size_t i = 0; i < COUNT_OF(kShowOrder); i++) {
        const uint8_t id = kShowOrder[i];
        submenu_add_item(h->submenu, g5_rgb_show_label(id), id, rgb_showcase_cb, p);
    }
    uint32_t sel = h->rgb_get_scene_state(h->app_ctx, G5_RGB_SCENE_SHOWCASE);
    if(sel == 0 && !h->rgb_get_show_active(h->app_ctx)) {
        sel = G5_RGB_SHOW_AUTO_TOUR;
    }
    submenu_set_selected_item(h->submenu, sel);
    view_dispatcher_switch_to_view(h->view_dispatcher, h->shared_view_ids[G5_SHARED_VIEW_SUBMENU]);
}

static bool rgb_showcase_scene_on_event(G5RgbPluginApp* p, SceneManagerEvent event) {
    UNUSED(p);
    UNUSED(event);
    return false;
}

static void rgb_showcase_scene_on_exit(G5RgbPluginApp* p) {
    const G5PluginHost* h = p->host;
    h->rgb_stop_show_if_active(h->app_ctx);
    h->led_reset(h->app_ctx);
    submenu_reset(h->submenu);
}

/* ---- Paged About / Help scene (4 pages: brand / repo / legal / FW) ------- */

typedef struct {
    G5RgbPluginApp* plugin;
    int page;
} AboutModel;

#define ABOUT_PAGES 4

static void rgb_free_about_view(G5RgbPluginApp* p) {
    if(!p || !p->about_view) return;
    const G5PluginHost* h = p->host;
    if(h && h->view_dispatcher) {
        if(!h->is_tearing_down || !h->is_tearing_down(h->app_ctx)) {
            view_dispatcher_switch_to_view(
                h->view_dispatcher, h->shared_view_ids[G5_SHARED_VIEW_HOME]);
        }
        view_dispatcher_remove_view(h->view_dispatcher, h->about_view_id);
    }
    view_free(p->about_view);
    p->about_view = NULL;
}

static void ghost_about_draw_callback(Canvas* canvas, void* model) {
    AboutModel* m = model;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    for(int i = 0; i < ABOUT_PAGES; i++) {
        int dy = 4 + i * 6;
        if(i == m->page)
            canvas_draw_box(canvas, 122, dy, 4, 4);
        else
            canvas_draw_frame(canvas, 122, dy, 4, 4);
    }

    const int tx = 56;
    if(m->page == 0) {
        canvas_draw_xbm(
            canvas, 3, 8, G5_BMP_QR_PINGEQUA_W, G5_BMP_QR_PINGEQUA_H, G5_BMP_QR_PINGEQUA_BITS);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str(canvas, tx, 18, "5Ghost");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, tx, 30, "WiFi Lab");
        canvas_draw_line(canvas, tx, 34, 119, 34);
        canvas_draw_str(canvas, tx, 46, "v" G5_PLUGIN_APP_VERSION);
        canvas_draw_str(canvas, tx, 58, "2.4 / 5 GHz");
    } else if(m->page == 1) {
        canvas_draw_xbm(
            canvas, 3, 8, G5_BMP_QR_GITHUB_W, G5_BMP_QR_GITHUB_H, G5_BMP_QR_GITHUB_BITS);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str(canvas, tx, 18, "Source");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, tx, 30, "& docs");
        canvas_draw_line(canvas, tx, 34, 119, 34);
        canvas_draw_str(canvas, tx, 46, "GitHub");
        canvas_draw_str(canvas, tx, 58, "pingequalab");
    } else if(m->page == 2) {
        canvas_draw_xbm(
            canvas, 4, 9, G5_BMP_GHOST_ABOUT_W, G5_BMP_GHOST_ABOUT_H, G5_BMP_GHOST_ABOUT_BITS);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str(canvas, tx, 18, "Legal");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, tx, 30, "Authorized");
        canvas_draw_line(canvas, tx, 34, 119, 34);
        canvas_draw_str(canvas, tx, 46, "Test what");
        canvas_draw_str(canvas, tx, 58, "you own.");
    } else {
        const G5PluginHost* h = m->plugin->host;
        G5IdentInfo ident;
        h->fw_get_ident_full(h->app_ctx, &ident);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 3, 9, "5Ghost FW");
        const char* badge = h->ident_about_badge(ident.status, ident.auth);
        int bw = canvas_string_width(canvas, badge) + 6;
        canvas_draw_box(canvas, 118 - bw, 1, bw, 10);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_str(canvas, 118 - bw + 3, 9, badge);
        canvas_set_color(canvas, ColorBlack);

        canvas_draw_frame(canvas, 3, 14, 116, 18);
        if(ident.status == G5_FW_NO_MODULE) {
            canvas_set_font(canvas, FontPrimary);
            canvas_draw_str_aligned(canvas, 10, 22, AlignLeft, AlignCenter, "No module");
        } else {
            const char* ver_str = ident.fw_version[0] ? ident.fw_version : "?";
            canvas_set_font(canvas, FontPrimary);
            canvas_draw_str_aligned(canvas, 8, 22, AlignLeft, AlignCenter, ver_str);
            canvas_set_font(canvas, FontSecondary);
            if(ident.status == G5_FW_UNOFFICIAL) {
                canvas_draw_str_aligned(canvas, 52, 22, AlignLeft, AlignCenter, "Unofficial");
            } else if(h->fw_update_available(ident.status, ident.fw_version)) {
                char up[22];
                snprintf(up, sizeof(up), ">%s upd", G5_PLUGIN_LATEST_FW);
                canvas_draw_str_aligned(canvas, 52, 22, AlignLeft, AlignCenter, up);
            } else {
                canvas_draw_line(canvas, 52, 22, 55, 25);
                canvas_draw_line(canvas, 55, 25, 61, 18);
                canvas_draw_str_aligned(canvas, 65, 22, AlignLeft, AlignCenter, "newest");
            }
        }
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 3, 44, "CAPS");
        static const char CAPS[] = "DSEBHLICK";
        for(int i = 0; i < 9; i++) {
            int bx = 30 + i * 10;
            char c[2] = {CAPS[i], '\0'};
            bool has = (ident.fw_caps[0] != '\0') && (strchr(ident.fw_caps, CAPS[i]) != NULL);
            int lx = bx + (9 - (int)canvas_string_width(canvas, c)) / 2;
            if(has) {
                canvas_draw_box(canvas, bx, 36, 9, 9);
                canvas_set_color(canvas, ColorWhite);
                canvas_draw_str(canvas, lx, 44, c);
                canvas_set_color(canvas, ColorBlack);
            } else {
                canvas_draw_frame(canvas, bx, 36, 9, 9);
                canvas_draw_str(canvas, lx, 44, c);
            }
        }
        canvas_draw_line(canvas, 3, 49, 124, 49);
        canvas_draw_str(canvas, 3, 59, "App v" G5_PLUGIN_APP_VERSION);
        char uid_lbl[G5_IDENT_UID_LBL_MAX];
        if(h->ident_format_uid_label(
               ident.status, ident.auth, ident.uid, ident.uid_seen, uid_lbl, sizeof(uid_lbl))) {
            int uw = canvas_string_width(canvas, uid_lbl);
            canvas_draw_str(canvas, 124 - uw, 59, uid_lbl);
        }
    }
}

static bool ghost_about_input_callback(InputEvent* event, void* context) {
    G5RgbPluginApp* p = context;
    if(!p || !p->about_view) return false;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;
    bool handled = false;
    with_view_model(
        p->about_view,
        AboutModel * m,
        {
            if(event->key == InputKeyDown) {
                m->page = (m->page < ABOUT_PAGES - 1) ? m->page + 1 : 0;
                handled = true;
            } else if(event->key == InputKeyUp) {
                m->page = (m->page > 0) ? m->page - 1 : ABOUT_PAGES - 1;
                handled = true;
            }
        },
        true);
    return handled;
}

static void help_scene_on_enter(G5RgbPluginApp* p) {
    const G5PluginHost* h = p->host;
    if(!p->about_view) {
        View* v = view_alloc();
        if(!v) return;
        view_set_context(v, p);
        view_allocate_model(v, ViewModelTypeLocking, sizeof(AboutModel));
        view_set_draw_callback(v, ghost_about_draw_callback);
        view_set_input_callback(v, ghost_about_input_callback);
        view_dispatcher_add_view(h->view_dispatcher, h->about_view_id, v);
        p->about_view = v;
    }
    with_view_model(
        p->about_view,
        AboutModel * m,
        {
            m->plugin = p;
            m->page = 0;
        },
        true);
    view_dispatcher_switch_to_view(h->view_dispatcher, h->about_view_id);
}

static bool help_scene_on_event(G5RgbPluginApp* p, SceneManagerEvent event) {
    UNUSED(p);
    UNUSED(event);
    return false;
}

static void help_scene_on_exit(G5RgbPluginApp* p) {
    rgb_free_about_view(p);
}

/* ---- Region scene -------------------------------------------------------- */

static void region_menu_cb(void* context, uint32_t index) {
    G5RgbPluginApp* p = context;
    const G5PluginHost* h = p->host;
    if(index > (uint32_t)G5AuditRegionJp) return;
    if(!h->region_save_and_send(h->app_ctx, (int)index)) return;
    view_dispatcher_send_custom_event(h->view_dispatcher, G5_EVT_DEFERRED_PREV_SCENE);
}

static void region_scene_on_enter(G5RgbPluginApp* p) {
    const G5PluginHost* h = p->host;
    submenu_reset(h->submenu);
    submenu_set_header(h->submenu, "Region");
    submenu_add_item(h->submenu, "LAB", G5AuditRegionLab, region_menu_cb, p);
    submenu_add_item(h->submenu, "US", G5AuditRegionUs, region_menu_cb, p);
    submenu_add_item(h->submenu, "EU", G5AuditRegionEu, region_menu_cb, p);
    submenu_add_item(h->submenu, "JP", G5AuditRegionJp, region_menu_cb, p);
    submenu_set_selected_item(h->submenu, (uint32_t)h->region_get(h->app_ctx));
    view_dispatcher_switch_to_view(h->view_dispatcher, h->shared_view_ids[G5_SHARED_VIEW_SUBMENU]);
}

static bool region_scene_on_event(G5RgbPluginApp* p, SceneManagerEvent event) {
    UNUSED(p);
    UNUSED(event);
    return false;
}

static void region_scene_on_exit(G5RgbPluginApp* p) {
    submenu_reset(p->host->submenu);
}

/* ---- Scan Rounds scene --------------------------------------------------- */

static void scan_rounds_menu_cb(void* context, uint32_t index) {
    G5RgbPluginApp* p = context;
    const G5PluginHost* h = p->host;
    if(index != 1u && index != 3u) return;
    h->scan_rounds_set(h->app_ctx, (int)index);
    view_dispatcher_send_custom_event(h->view_dispatcher, G5_EVT_DEFERRED_PREV_SCENE);
}

static void scan_rounds_scene_on_enter(G5RgbPluginApp* p) {
    const G5PluginHost* h = p->host;
    submenu_reset(h->submenu);
    submenu_set_header(h->submenu, "Scan rounds");
    submenu_add_item(h->submenu, "1 round", 1u, scan_rounds_menu_cb, p);
    submenu_add_item(h->submenu, "3 rounds", 3u, scan_rounds_menu_cb, p);
    submenu_set_selected_item(h->submenu, (uint32_t)h->scan_rounds_get(h->app_ctx));
    view_dispatcher_switch_to_view(h->view_dispatcher, h->shared_view_ids[G5_SHARED_VIEW_SUBMENU]);
}

static bool scan_rounds_scene_on_event(G5RgbPluginApp* p, SceneManagerEvent event) {
    UNUSED(p);
    UNUSED(event);
    return false;
}

static void scan_rounds_scene_on_exit(G5RgbPluginApp* p) {
    submenu_reset(p->host->submenu);
}

static void* rgb_plugin_create(const G5PluginHost* host) {
    if(!host || host->abi_version != G5_PLUGIN_API_VER) return NULL;
    G5RgbPluginApp* p = calloc(1, sizeof(G5RgbPluginApp));
    if(!p) return NULL;
    p->host = host;
    host->rgb_get_cfg(host->app_ctx, &p->rgb_cfg);
    return p;
}

static void rgb_plugin_destroy(void* ctx) {
    G5RgbPluginApp* p = ctx;
    if(!p) return;
    rgb_free_about_view(p);
    const G5PluginHost* h = p->host;
    if(h) {
        if(h->rgb_stop_show_if_active) h->rgb_stop_show_if_active(h->app_ctx);
        if(p->rgb_dirty) rgb_plugin_save(p);
        if(h->led_reset) h->led_reset(h->app_ctx);
        if(h->variable_list) {
            if(h->varlist_noop_enter_cb) {
                variable_item_list_set_enter_callback(
                    h->variable_list, h->varlist_noop_enter_cb, NULL);
            }
            variable_item_list_reset(h->variable_list);
        }
        if(h->submenu) submenu_reset(h->submenu);
        if(h->byte_input) {
            byte_input_set_result_callback(h->byte_input, NULL, NULL, NULL, NULL, 0);
            byte_input_set_header_text(h->byte_input, h->empty_str);
        }
    }
    free(p);
}

static void rgb_plugin_on_scene_enter(void* ctx, uint8_t local_scene) {
    G5RgbPluginApp* p = ctx;
    if(!p) return;
    switch(local_scene) {
    case G5_RGB_SCENE_SETTINGS:
        rgb_settings_scene_on_enter(p);
        break;
    case G5_RGB_SCENE_COLORS:
        rgb_colors_scene_on_enter(p);
        break;
    case G5_RGB_SCENE_HEX:
        rgb_color_hex_scene_on_enter(p);
        break;
    case G5_RGB_SCENE_SHOWCASE:
        rgb_showcase_scene_on_enter(p);
        break;
    case G5_RGB_SCENE_HELP:
        help_scene_on_enter(p);
        break;
    case G5_RGB_SCENE_REGION:
        region_scene_on_enter(p);
        break;
    case G5_RGB_SCENE_SCAN_ROUNDS:
        scan_rounds_scene_on_enter(p);
        break;
    default:
        break;
    }
}

static bool rgb_plugin_on_scene_event(void* ctx, uint8_t local_scene, SceneManagerEvent event) {
    G5RgbPluginApp* p = ctx;
    if(!p) return false;
    switch(local_scene) {
    case G5_RGB_SCENE_SETTINGS:
        return rgb_settings_scene_on_event(p, event);
    case G5_RGB_SCENE_COLORS:
        return rgb_colors_scene_on_event(p, event);
    case G5_RGB_SCENE_HEX:
        return rgb_color_hex_scene_on_event(p, event);
    case G5_RGB_SCENE_SHOWCASE:
        return rgb_showcase_scene_on_event(p, event);
    case G5_RGB_SCENE_HELP:
        return help_scene_on_event(p, event);
    case G5_RGB_SCENE_REGION:
        return region_scene_on_event(p, event);
    case G5_RGB_SCENE_SCAN_ROUNDS:
        return scan_rounds_scene_on_event(p, event);
    default:
        return false;
    }
}

static void rgb_plugin_on_scene_exit(void* ctx, uint8_t local_scene) {
    G5RgbPluginApp* p = ctx;
    if(!p) return;
    switch(local_scene) {
    case G5_RGB_SCENE_SETTINGS:
        rgb_settings_scene_on_exit(p);
        break;
    case G5_RGB_SCENE_COLORS:
        rgb_colors_scene_on_exit(p);
        break;
    case G5_RGB_SCENE_HEX:
        rgb_color_hex_scene_on_exit(p);
        break;
    case G5_RGB_SCENE_SHOWCASE:
        rgb_showcase_scene_on_exit(p);
        break;
    case G5_RGB_SCENE_HELP:
        help_scene_on_exit(p);
        break;
    case G5_RGB_SCENE_REGION:
        region_scene_on_exit(p);
        break;
    case G5_RGB_SCENE_SCAN_ROUNDS:
        scan_rounds_scene_on_exit(p);
        break;
    default:
        break;
    }
}

static const G5PluginVtable kRgbPluginVtable = {
    .abi_version = G5_PLUGIN_API_VER,
    .kind = G5_PLUGIN_RGB,
    .create = rgb_plugin_create,
    .destroy = rgb_plugin_destroy,
    .on_scene_enter = rgb_plugin_on_scene_enter,
    .on_scene_event = rgb_plugin_on_scene_event,
    .on_scene_exit = rgb_plugin_on_scene_exit,
    .on_uart_line = NULL,
};

static const FlipperAppPluginDescriptor kRgbPluginDescriptor = {
    .appid = G5_PLUGIN_APP_ID,
    .ep_api_version = G5_PLUGIN_API_VER,
    .entry_point = &kRgbPluginVtable,
};

const FlipperAppPluginDescriptor* g5_rgb_plugin_ep(void) {
    return &kRgbPluginDescriptor;
}
