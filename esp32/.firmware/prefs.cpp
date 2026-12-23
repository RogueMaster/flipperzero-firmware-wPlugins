#include "prefs.h"
#include "blackbox.h"   // BLACKBOX_DEFAULT_ENABLED
#include <Preferences.h>
#include <nvs.h>

static Preferences g_prefs;
static const char *NS = "fsd";

bool prefs_namespace_exists(const char *ns) {
    nvs_handle_t h;
    if (nvs_open(ns, NVS_READONLY, &h) != ESP_OK) return false;
    nvs_close(h);
    return true;
}

void prefs_load(FSDState *state) {
    if (prefs_namespace_exists(NS)) g_prefs.begin(NS, /*readOnly=*/true);
    if (!g_prefs.isKey("ok")) {
        Serial.println("[NVS] No saved settings found (first boot)");
        g_prefs.end();
        return;
    }
    state->nag_killer               = g_prefs.getBool("nag",    true);
    state->continuous_ap            = g_prefs.getBool("contap", false);
    state->ap_first                 = g_prefs.getBool("apfirst",false);
    state->ap_first_edge            = g_prefs.getBool("apfe",   false);
    state->ap_first_minimal         = g_prefs.getBool("apmi",   false);
    state->nag_epas_faithful        = g_prefs.getBool("nagf",   false);
    state->soft_engage              = g_prefs.getBool("soft",   false);
    state->nag_burst                = g_prefs.getBool("nagb",   false);
    state->abort_guard              = g_prefs.getBool("abortg", false);
    state->suppress_speed_chime     = g_prefs.getBool("chime",  true);
    state->ignore_ota               = g_prefs.getBool("ignota", false);
    state->fsd_unlock               = g_prefs.getBool("unlock", false);
    state->hw3_speed_override       = g_prefs.getBool("hw3spd", false);  // legacy HW3 speed write (#209)
    state->force_fsd                = g_prefs.getBool("force",  false);
    state->china_mode               = g_prefs.getBool("china",  false);
    state->tlssc_restore            = g_prefs.getBool("tlssc",  false);
    state->tlssc_no_reboot          = g_prefs.getBool("tlsscnr", false); // boot/wake replay
    {   // restore the cached SELF_DRIVING 0x331 payload for boot/wake replay
        uint8_t buf[8] = {0};
        size_t got = g_prefs.getBytes("tlsscc", buf, sizeof(buf));
        uint8_t dlc = g_prefs.getUChar("tlsscd", 0);
        if (got == sizeof(buf) && dlc >= 1 && dlc <= 8) {
            for (uint8_t i = 0; i < 8; i++) state->tlssc_cache[i] = buf[i];
            state->tlssc_cache_dlc = dlc;
        }
    }
    state->precondition             = g_prefs.getBool("precond",false);
    state->emergency_vehicle_detect = g_prefs.getBool("emrg",   false);
    state->summon_unlock            = g_prefs.getBool("summon", false);
    state->continue_on_green        = g_prefs.getBool("cog",    false);
    state->assist_tlssc_bit38       = g_prefs.getBool("tlssc38", false);
    state->assist_rhd_override       = g_prefs.getBool("rhd",    false);
    state->assist_telemetry_off      = g_prefs.getBool("teloff", false);
    state->apmv3_branch             = g_prefs.getUChar("apmv3", 0xFF);  // AP branch/tier selector, 0xFF = OFF
    state->bms_output               = g_prefs.getBool("bms",    false);
    state->firmware_14x_warning     = g_prefs.getBool("14x",    true);
    state->blackbox_enabled         = g_prefs.getBool("bbx",    BLACKBOX_DEFAULT_ENABLED);
    state->track_mode_inject        = g_prefs.getBool("tmInj",  false);
    state->track_rotation_pct       = g_prefs.getUChar("tmRot", 100);
    state->track_stability_pct      = g_prefs.getUChar("tmStab", 30);
    state->track_post_cooling       = g_prefs.getBool("tmPC",   false);
    state->track_cmp_overclock      = g_prefs.getBool("tmCO",   false);
    state->accel_mode               = g_prefs.getUChar("accel", ACCEL_MODE_OFF);  // Acceleration Mode (#211)
    if (state->accel_mode > ACCEL_MODE_PERFORMANCE) state->accel_mode = ACCEL_MODE_OFF;
    state->cp_type_eu_rewrite       = g_prefs.getBool("cpeu",   false);  // EU CP Type rewrite (#228)
#if defined(BOARD_TTGO_DISPLAY)
    state->display_enabled          = g_prefs.getBool("disp",   true);
    state->display_brightness       = g_prefs.getUChar("disp_br", 50);
    state->display_timeout_s        = g_prefs.getUInt("disp_to",  60);
#endif
    state->sleep_idle_ms            = g_prefs.getUInt("sleep",  SLEEP_IDLE_MS);
    state->mcp_rx_task              = g_prefs.getBool("mcprx",  false);  // MCP2515 RX task
    state->web_second_core         = g_prefs.getBool("webtask", false);  // web server on core 0 (restart to apply)
    state->rx_id_whitelist         = g_prefs.getBool("rxfilter", false); // RX ID whitelist (performance), default OFF

    // WiFi
    if (g_prefs.isKey("wss")) g_prefs.getString("wss").toCharArray(state->wifi_ssid, sizeof(state->wifi_ssid));
    if (g_prefs.isKey("wsp")) g_prefs.getString("wsp").toCharArray(state->wifi_pass, sizeof(state->wifi_pass));
    state->wifi_hidden = g_prefs.getBool("wsh", false);
    if (g_prefs.isKey("stas")) g_prefs.getString("stas").toCharArray(state->wifi_sta_ssid, sizeof(state->wifi_sta_ssid));
    if (g_prefs.isKey("stap")) g_prefs.getString("stap").toCharArray(state->wifi_sta_pass, sizeof(state->wifi_sta_pass));
    if (g_prefs.isKey("host")) g_prefs.getString("host").toCharArray(state->wifi_hostname, sizeof(state->wifi_hostname));

    state->op_mode = (OpMode)g_prefs.getUChar("mode", (uint8_t)OpMode_ListenOnly);
    // Manual HW selection (#110); TeslaHW_Unknown = auto-detect.
    state->hw_override = (TeslaHWVersion)g_prefs.getUChar("hwov", (uint8_t)TeslaHW_Unknown);

    // Configurable nag-context signal mapping (#122)
    state->cfg_das_id        = g_prefs.getUShort("cdid",  0);
    state->cfg_apstate_byte  = g_prefs.getUChar("capb",   0);
    state->cfg_apstate_shift = g_prefs.getUChar("caps",   0);
    state->cfg_apstate_mask  = g_prefs.getUChar("capm",   0x0F);
    state->cfg_handson_byte  = g_prefs.getUChar("chob",   0);
    state->cfg_handson_shift = g_prefs.getUChar("chos",   0);
    state->cfg_handson_mask  = g_prefs.getUChar("chom",   0x0F);
    state->cfg_steer_id      = g_prefs.getUShort("csid",  0);
    state->cfg_steer_hi      = g_prefs.getUChar("cshi",   0);   // hi == lo: not mapped
    state->cfg_steer_lo      = g_prefs.getUChar("cslo",   0);

    Serial.printf("[NVS] Loaded: FSDUnlock=%d HW3Spd=%d NAG=%d ContinuousAP=%d IgnoreOTA=%d China=%d Chime=%d Summon=%d COG=%d TLSSC38=%d RHD=%d TelOff=%d APMv3=%d TrkMode=%d/%u/%u/%d/%d Accel=%u Sleep=%u AP=\"%s\" STA=\"%s\" HIDDEN=%d\n",
                  state->fsd_unlock, state->hw3_speed_override, state->nag_killer, state->continuous_ap, state->ignore_ota,
                  state->china_mode, state->suppress_speed_chime, state->summon_unlock,
                  state->continue_on_green, state->assist_tlssc_bit38, state->assist_rhd_override, state->assist_telemetry_off,
                  state->apmv3_branch, state->track_mode_inject, state->track_rotation_pct,
                  state->track_stability_pct, state->track_post_cooling, state->track_cmp_overclock,
                  state->accel_mode, state->sleep_idle_ms, state->wifi_ssid, state->wifi_sta_ssid,
                  state->wifi_hidden);
    g_prefs.end();
}

void prefs_clear() {
    g_prefs.begin(NS, /*readOnly=*/false);
    g_prefs.clear();
    g_prefs.end();
    Serial.println("[NVS] All settings erased — factory reset");
}

void prefs_save(const FSDState *state) {
    g_prefs.begin(NS, /*readOnly=*/false);
    g_prefs.putBool("ok",     true);
    g_prefs.putBool("nag",    state->nag_killer);
    g_prefs.putBool("contap", state->continuous_ap);
    g_prefs.putBool("apfirst",state->ap_first);
    g_prefs.putBool("apfe",   state->ap_first_edge);
    g_prefs.putBool("apmi",   state->ap_first_minimal);
    g_prefs.putBool("nagf",   state->nag_epas_faithful);
    g_prefs.putBool("soft",   state->soft_engage);
    g_prefs.putBool("nagb",   state->nag_burst);
    g_prefs.putBool("abortg", state->abort_guard);
    g_prefs.putBool("chime",  state->suppress_speed_chime);
    g_prefs.putBool("ignota", state->ignore_ota);
    g_prefs.putBool("unlock", state->fsd_unlock);
    g_prefs.putBool("hw3spd", state->hw3_speed_override);
    g_prefs.putBool("force",  state->force_fsd);
    g_prefs.putBool("china",  state->china_mode);
    g_prefs.putBool("tlssc",  state->tlssc_restore);
    g_prefs.putBool("tlsscnr", state->tlssc_no_reboot);
    g_prefs.putBool("precond",state->precondition);
    g_prefs.putBool("emrg",   state->emergency_vehicle_detect);
    g_prefs.putBool("summon", state->summon_unlock);
    g_prefs.putBool("cog",    state->continue_on_green);
    g_prefs.putBool("tlssc38", state->assist_tlssc_bit38);
    g_prefs.putBool("rhd",    state->assist_rhd_override);
    g_prefs.putBool("teloff", state->assist_telemetry_off);
    g_prefs.putUChar("apmv3", state->apmv3_branch);  // AP branch/tier selector, 0xFF = OFF
    g_prefs.putBool("bms",    state->bms_output);
    g_prefs.putBool("14x",    state->firmware_14x_warning);
    g_prefs.putBool("bbx",    state->blackbox_enabled);
    g_prefs.putBool("tmInj",  state->track_mode_inject);
    g_prefs.putUChar("tmRot", state->track_rotation_pct);
    g_prefs.putUChar("tmStab",state->track_stability_pct);
    g_prefs.putBool("tmPC",   state->track_post_cooling);
    g_prefs.putBool("tmCO",   state->track_cmp_overclock);
    g_prefs.putUChar("accel", state->accel_mode);   // Acceleration Mode (#211), 0 = Off
    g_prefs.putBool("cpeu",   state->cp_type_eu_rewrite);  // EU CP Type rewrite (#228)
#if defined(BOARD_TTGO_DISPLAY)
    g_prefs.putBool("disp",   state->display_enabled);
    g_prefs.putUChar("disp_br", state->display_brightness);
    g_prefs.putUInt("disp_to",  state->display_timeout_s);
#endif
    g_prefs.putUInt("sleep",  state->sleep_idle_ms);
    g_prefs.putBool("mcprx",  state->mcp_rx_task);  // MCP2515 RX task
    g_prefs.putBool("webtask", state->web_second_core);  // web server on core 0 (restart to apply)
    g_prefs.putBool("rxfilter", state->rx_id_whitelist); // RX ID whitelist (performance)

    // WiFi
    g_prefs.putString("wss",  state->wifi_ssid);
    g_prefs.putString("wsp",  state->wifi_pass);
    g_prefs.putBool("wsh",    state->wifi_hidden);
    g_prefs.putString("stas", state->wifi_sta_ssid);
    g_prefs.putString("stap", state->wifi_sta_pass);
    g_prefs.putString("host", state->wifi_hostname);

    g_prefs.putUChar("mode",  (uint8_t)state->op_mode);
    g_prefs.putUChar("hwov",  (uint8_t)state->hw_override);   // manual HW selection (#110)

    // Configurable nag-context signal mapping (#122)
    g_prefs.putUShort("cdid", state->cfg_das_id);
    g_prefs.putUChar("capb",  state->cfg_apstate_byte);
    g_prefs.putUChar("caps",  state->cfg_apstate_shift);
    g_prefs.putUChar("capm",  state->cfg_apstate_mask);
    g_prefs.putUChar("chob",  state->cfg_handson_byte);
    g_prefs.putUChar("chos",  state->cfg_handson_shift);
    g_prefs.putUChar("chom",  state->cfg_handson_mask);
    g_prefs.putUShort("csid", state->cfg_steer_id);
    g_prefs.putUChar("cshi",  state->cfg_steer_hi);
    g_prefs.putUChar("cslo",  state->cfg_steer_lo);

    Serial.printf("[NVS] Saved: FSDUnlock=%d HW3Spd=%d NAG=%d ContinuousAP=%d IgnoreOTA=%d China=%d Chime=%d Summon=%d COG=%d TLSSC38=%d RHD=%d TelOff=%d APMv3=%d TrkMode=%d/%u/%u/%d/%d Accel=%u Sleep=%u AP=\"%s\" STA=\"%s\" HIDDEN=%d\n",
                  state->fsd_unlock, state->hw3_speed_override, state->nag_killer, state->continuous_ap, state->ignore_ota,
                  state->china_mode, state->suppress_speed_chime, state->summon_unlock,
                  state->continue_on_green, state->assist_tlssc_bit38, state->assist_rhd_override, state->assist_telemetry_off,
                  state->apmv3_branch, state->track_mode_inject, state->track_rotation_pct,
                  state->track_stability_pct, state->track_post_cooling, state->track_cmp_overclock,
                  state->accel_mode, state->sleep_idle_ms, state->wifi_ssid, state->wifi_sta_ssid,
                  state->wifi_hidden);
    g_prefs.end();
}

// TLSSC No-Reboot: persist just the cached SELF_DRIVING 0x331 payload + dlc.
// Called only when the cache changes (fsd_tlssc_cache_update returned true), so
// it does not touch NVS on every ~1 Hz 0x331 frame.
void prefs_save_tlssc_cache(const FSDState *state) {
    g_prefs.begin(NS, /*readOnly=*/false);
    g_prefs.putBytes("tlsscc", state->tlssc_cache, sizeof(state->tlssc_cache));
    g_prefs.putUChar("tlsscd", state->tlssc_cache_dlc);
    g_prefs.end();
}
