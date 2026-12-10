#include "wiim_peer_logic.h"

#include <string.h>

static const WiimAutoSleepTiming wiim_auto_sleep_timings[WiimAutoSleepCount] = {
    [WiimAutoSleep45s] = {.connected_ms = 45000U, .disconnected_ms = 90000U},
    [WiimAutoSleep15s] = {.connected_ms = 15000U, .disconnected_ms = 45000U},
    [WiimAutoSleep2m] = {.connected_ms = 120000U, .disconnected_ms = 180000U},
    [WiimAutoSleep5m] = {.connected_ms = 300000U, .disconnected_ms = 300000U},
    [WiimAutoSleepOff] = {.connected_ms = 0U, .disconnected_ms = 0U},
};

static const WiimAutoSleepPreset wiim_auto_sleep_cycle[WiimAutoSleepCount] = {
    WiimAutoSleep15s,
    WiimAutoSleep45s,
    WiimAutoSleep2m,
    WiimAutoSleep5m,
    WiimAutoSleepOff,
};

_Static_assert(
    (sizeof(wiim_auto_sleep_timings) / sizeof(wiim_auto_sleep_timings[0])) ==
        (size_t)WiimAutoSleepCount,
    "wiim_auto_sleep_timings length must match WiimAutoSleepCount");
_Static_assert(
    (sizeof(wiim_auto_sleep_cycle) / sizeof(wiim_auto_sleep_cycle[0])) ==
        (size_t)WiimAutoSleepCount,
    "wiim_auto_sleep_cycle length must match WiimAutoSleepCount");

static WiimAutoSleepPreset wiim_peer_clamp_auto_sleep(WiimAutoSleepPreset preset) {
    return ((unsigned)preset < (unsigned)WiimAutoSleepCount) ? preset : WiimAutoSleep45s;
}

bool wiim_peer_addr_is_rpa(uint8_t addr_type, const uint8_t addr[6]) {
    return (addr != NULL) && ((addr_type & 0x01U) == 0x01U) && ((addr[5] & 0xC0U) == 0x40U);
}

bool wiim_peer_should_suppress_connect(
    bool timeout_exit_enabled,
    bool expected_valid,
    uint8_t expected_addr_type,
    const uint8_t expected_addr[6],
    uint8_t peer_addr_type,
    const uint8_t peer_addr[6]) {
    if(!timeout_exit_enabled || (peer_addr == NULL)) {
        return false;
    }
    if(!expected_valid || (expected_addr == NULL)) {
        return true;
    }

    const uint8_t norm_exp = (uint8_t)(expected_addr_type & 0x01U);
    const uint8_t norm_peer = (uint8_t)(peer_addr_type & 0x01U);

    if(wiim_peer_addr_is_rpa(norm_exp, expected_addr)) {
        return wiim_peer_addr_is_rpa(norm_peer, peer_addr);
    }

    return (norm_peer == norm_exp) && (memcmp(peer_addr, expected_addr, 6U) == 0);
}

bool wiim_peer_should_arm_timeout_exit(
    bool is_bonded,
    bool has_persisted_cccds,
    bool bond_lost_fallback,
    bool numeric_compare_fallback) {
    return is_bonded && has_persisted_cccds && !bond_lost_fallback && !numeric_compare_fallback;
}

WiimKeysProbeResult wiim_peer_classify_keys_metadata(
    bool meta_ok,
    uint8_t magic,
    uint8_t version,
    size_t payload_size) {
    WiimKeysProbeResult res = {
        .valid = false,
        .needs_clean_store = true,
        .is_bonded = false,
        .has_persisted_cccds = false,
        .future_version = false,
    };

    if(!meta_ok || ((unsigned)magic != WIIM_BT_KEYS_MAGIC)) {
        return res;
    }

    if((unsigned)version > WIIM_BT_KEYS_MAX_VERSION) {
        /* Future firmware key-store schema: preserve without destructive wipe,
         * keep has_persisted_cccds conservative (false) so silent timeout-exit
         * stays disarmed on unrecognized schemas. */
        res.valid = true;
        res.needs_clean_store = false;
        res.is_bonded = (payload_size > WIIM_BT_KEYS_EMPTY_PAYLOAD);
        res.has_persisted_cccds = false;
        res.future_version = true;
        return res;
    }

    /* Known versions (v0 and v1) both require >= 32 B payload to reject truncated files. */
    if(payload_size < WIIM_BT_KEYS_MIN_V1_PAYLOAD) {
        return res;
    }

    res.valid = true;
    res.needs_clean_store = false;
    if(payload_size > WIIM_BT_KEYS_EMPTY_PAYLOAD) {
        res.is_bonded = true;
        res.has_persisted_cccds = (payload_size >= WIIM_BT_KEYS_CCCD_PAYLOAD);
    }
    return res;
}

WiimPeerNormalizeResult wiim_peer_normalize_v2(
    WiimPeerRecord* record,
    bool is_bonded,
    bool needs_clean_store,
    bool keys_stat_error) {
    WiimPeerNormalizeResult res = {
        .bond_lost_fallback = false,
        .preset_bank_high = false,
        .need_persist = false,
        .auto_sleep_preset = WiimAutoSleep45s,
    };
    if(record == NULL) {
        return res;
    }

    record->has_addr = record->has_addr ? 1U : 0U;
    record->addr_type &= 0x01U;

    const uint8_t raw_flags = record->flags;
    const bool had_bond_lost = ((raw_flags & WIIM_PEER_FLAG_BOND_LOST_FALLBACK) != 0U) &&
                               is_bonded;
    record->flags = had_bond_lost ? WIIM_PEER_FLAG_BOND_LOST_FALLBACK :
                                    WIIM_PEER_FLAG_TIMEOUT_EXIT;
    if((record->flags != raw_flags) && !keys_stat_error) {
        res.need_persist = true;
    }

    if(record->auto_sleep_preset >= (uint8_t)WiimAutoSleepCount) {
        record->auto_sleep_preset = (uint8_t)WiimAutoSleep45s;
        if(!keys_stat_error) {
            res.need_persist = true;
        }
    }

    const uint8_t raw_prefs = record->ui_prefs;
    record->ui_prefs = (uint8_t)(raw_prefs & WIIM_PEER_PREFS_MASK);
    if((record->ui_prefs != raw_prefs) && !keys_stat_error) {
        res.need_persist = true;
    }
    record->reserved = 0U;

    if(!is_bonded) {
        const bool had_stale_addr = (record->has_addr != 0U);
        record->has_addr = 0U;
        record->addr_type = 0U;
        memset(record->addr, 0, sizeof(record->addr));
        if(needs_clean_store && had_stale_addr && !keys_stat_error) {
            res.need_persist = true;
        }
    }

    res.bond_lost_fallback = had_bond_lost;
    res.preset_bank_high = ((record->ui_prefs & WIIM_PEER_PREF_PRESET_BANK_HIGH) != 0U);
    res.auto_sleep_preset = (WiimAutoSleepPreset)record->auto_sleep_preset;
    return res;
}

WiimPeerNormalizeResult
    wiim_peer_upgrade_v1_to_v2(const WiimPeerRecord* v1_record, WiimPeerRecord* v2_out) {
    WiimAutoSleepPreset preset = WiimAutoSleep45s;
    if((v1_record != NULL) && (v1_record->auto_sleep_preset < (uint8_t)WiimAutoSleepCount)) {
        preset = (WiimAutoSleepPreset)v1_record->auto_sleep_preset;
    }

    if(v2_out != NULL) {
        wiim_peer_init_defaults(v2_out, preset, false);
    }

    WiimPeerNormalizeResult res = {
        .bond_lost_fallback = false,
        .preset_bank_high = false,
        .need_persist = (v1_record != NULL) && (v2_out != NULL),
        .auto_sleep_preset = preset,
    };
    return res;
}

WiimPeerFallbackResult wiim_peer_eval_corrupt_or_unknown(
    bool meta_ok,
    uint8_t magic,
    uint8_t version,
    bool is_bonded,
    bool keys_stat_error) {
    const bool is_future_version = meta_ok && ((unsigned)magic == WIIM_PEER_STORAGE_MAGIC) &&
                                   ((unsigned)version > WIIM_PEER_STORAGE_VERSION);
    WiimPeerFallbackResult res = {
        .preserve_bond = true,
        .clear_persisted_cccds = is_bonded,
        .need_persist = !keys_stat_error && !is_future_version,
    };
    return res;
}

void wiim_peer_init_defaults(
    WiimPeerRecord* record,
    WiimAutoSleepPreset saved_auto_sleep,
    bool saved_bank_high) {
    if(record == NULL) {
        return;
    }
    memset(record, 0, sizeof(*record));
    record->flags = WIIM_PEER_FLAG_TIMEOUT_EXIT;
    record->auto_sleep_preset = (uint8_t)wiim_peer_clamp_auto_sleep(saved_auto_sleep);
    record->ui_prefs = saved_bank_high ? WIIM_PEER_PREF_PRESET_BANK_HIGH : 0U;
    record->reserved = 0U;
}

bool wiim_peer_bank_pref_differs(const WiimPeerRecord* record, bool bank_high) {
    if(record == NULL) {
        return false;
    }
    const uint8_t desired = bank_high ? WIIM_PEER_PREF_PRESET_BANK_HIGH : 0U;
    return desired != (uint8_t)(record->ui_prefs & WIIM_PEER_PREFS_MASK);
}

void wiim_peer_set_bank_pref(WiimPeerRecord* record, bool bank_high) {
    if(record == NULL) {
        return;
    }
    record->ui_prefs = bank_high ? WIIM_PEER_PREF_PRESET_BANK_HIGH : 0U;
    record->reserved = 0U;
}

WiimAutoSleepTiming wiim_peer_auto_sleep_timing(WiimAutoSleepPreset preset) {
    return wiim_auto_sleep_timings[wiim_peer_clamp_auto_sleep(preset)];
}

WiimAutoSleepPreset wiim_peer_step_auto_sleep(WiimAutoSleepPreset current, int8_t delta) {
    uint8_t idx = 1U; /* Default to WiimAutoSleep45s when current is unrecognized */
    for(uint8_t i = 0U; i < (uint8_t)WiimAutoSleepCount; i++) {
        if(wiim_auto_sleep_cycle[i] == current) {
            idx = i;
            break;
        }
    }

    if(delta < 0) {
        idx = (idx == 0U) ? (uint8_t)(WiimAutoSleepCount - 1U) : (uint8_t)(idx - 1U);
    } else if(delta > 0) {
        idx = (uint8_t)((idx + 1U) % (uint8_t)WiimAutoSleepCount);
    }

    return wiim_auto_sleep_cycle[idx];
}
