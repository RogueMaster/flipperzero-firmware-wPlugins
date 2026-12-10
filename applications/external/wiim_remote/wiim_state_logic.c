#include "wiim_state_logic.h"

#include <stddef.h>

_Static_assert(
    WIIM_QUEUE_RESERVE_CRITICAL < WIIM_QUEUE_RESERVE_PRESS,
    "Critical queue reserve must be strictly smaller than press reserve");
_Static_assert(
    WIIM_QUEUE_RESERVE_PRESS < WIIM_QUEUE_RESERVE_REPEAT,
    "Press queue reserve must be strictly smaller than repeat reserve");
_Static_assert(
    WIIM_REPLAY_DELAY_BONDED_MS < WIIM_REPLAY_DELAY_INITIAL_PAIR_MS,
    "Bonded replay delay must be strictly shorter than initial-pair replay delay");
_Static_assert(
    WIIM_PAIR_MODE_SLEEP_MS == 300000U,
    "Pair mode unattended safety timeout must be 300,000 ms (5 minutes)");
_Static_assert(WiimSleepNone == 0, "WiimSleepNone discriminant must be 0");
_Static_assert(WiimSleepConnectedStandby == 1, "WiimSleepConnectedStandby discriminant must be 1");
_Static_assert(
    WiimSleepDisconnectedRadioOff == 2,
    "WiimSleepDisconnectedRadioOff discriminant must be 2");
_Static_assert(WiimSleepDarkReconnect == 3, "WiimSleepDarkReconnect discriminant must be 3");
_Static_assert(WIIM_LED_CONNECT_CONFIRM_MS == 500U, "Connect confirm LED duration must be 500 ms");
_Static_assert(WIIM_LED_FLASH_GAP_BATTERY_MS == 80U, "Battery LED flash cooldown must be 80 ms");
_Static_assert(WIIM_LED_FLASH_GAP_USB_MS == 180U, "USB-C LED flash cooldown must be 180 ms");
_Static_assert(
    WIIM_LED_FLASH_GAP_BATTERY_MS < WIIM_LED_FLASH_GAP_USB_MS,
    "Battery LED flash cooldown must be strictly shorter than USB-C cooldown");
_Static_assert(WIIM_LED_ERROR_DEDUP_GAP_MS == 300U, "Error LED flash dedup gap must be 300 ms");
_Static_assert(
    WIIM_REPAIR_WIPE_FALLBACK_MS == 250U,
    "Host Repair local wipe fallback timeout must be 250 ms");
_Static_assert(
    WIIM_SUPPRESSED_DISC_SETTLE_MS == 5U,
    "Suppressed disconnect settle delay must be 5 ms");
_Static_assert(
    WIIM_ADV_LIVE_RECOVERY_MS == 250U,
    "Primary ADV live recovery timeout must be 250 ms");
_Static_assert(WiimAdvRecoveryReset == 0, "WiimAdvRecoveryReset discriminant must be 0");
_Static_assert(WiimAdvRecoveryWait == 1, "WiimAdvRecoveryWait discriminant must be 1");
_Static_assert(WiimAdvRecoveryPromote == 2, "WiimAdvRecoveryPromote discriminant must be 2");
_Static_assert(WiimLocalWipeUserUnpair == 0, "WiimLocalWipeUserUnpair discriminant must be 0");
_Static_assert(WiimLocalWipeHostRepair == 1, "WiimLocalWipeHostRepair discriminant must be 1");
_Static_assert(
    WiimLocalWipeSuppressedBondLost == 2,
    "WiimLocalWipeSuppressedBondLost discriminant must be 2");
_Static_assert(
    WiimBondLostActionSoftFallback == 0,
    "WiimBondLostActionSoftFallback discriminant must be 0");
_Static_assert(
    WiimBondLostActionSelfHealWipe == 1,
    "WiimBondLostActionSelfHealWipe discriminant must be 1");
_Static_assert(WiimDisconnectActionNone == 0, "WiimDisconnectActionNone discriminant must be 0");
_Static_assert(
    WiimDisconnectActionRunRepairWipe == 1,
    "WiimDisconnectActionRunRepairWipe discriminant must be 1");
_Static_assert(
    WiimDisconnectActionDelayAndRestartAdv == 2,
    "WiimDisconnectActionDelayAndRestartAdv discriminant must be 2");
_Static_assert(
    WiimDisconnectActionAdoptFirmwareAdv == 3,
    "WiimDisconnectActionAdoptFirmwareAdv discriminant must be 3");
_Static_assert(WiimLedBaseOff == 0, "WiimLedBaseOff discriminant must be 0");
_Static_assert(WiimLedBaseWaiting == 1, "WiimLedBaseWaiting discriminant must be 1");
_Static_assert(WiimLedBasePairMode == 2, "WiimLedBasePairMode discriminant must be 2");
_Static_assert(WiimLedBaseConnecting == 3, "WiimLedBaseConnecting discriminant must be 3");
_Static_assert(WiimLedBaseConnectConfirm == 4, "WiimLedBaseConnectConfirm discriminant must be 4");
_Static_assert(WiimLedBaseTxHold == 5, "WiimLedBaseTxHold discriminant must be 5");
_Static_assert(WiimLedFlashTxTap == 0, "WiimLedFlashTxTap discriminant must be 0");
_Static_assert(WiimLedFlashBtPairDone == 1, "WiimLedFlashBtPairDone discriminant must be 1");
_Static_assert(WiimLedFlashQueued == 2, "WiimLedFlashQueued discriminant must be 2");
_Static_assert(WiimLedFlashReject == 3, "WiimLedFlashReject discriminant must be 3");
_Static_assert(WiimLedFlashError == 4, "WiimLedFlashError discriminant must be 4");
_Static_assert(WiimLedFlashUnpair == 5, "WiimLedFlashUnpair discriminant must be 5");

bool wiim_state_is_link_ready(bool link_active, bool link_encrypted, bool bt_connected) {
    return link_active ? link_encrypted : bt_connected;
}

bool wiim_state_tick_elapsed(uint32_t now_tick, uint32_t start_tick, uint32_t duration_ticks) {
    return (uint32_t)(now_tick - start_tick) >= duration_ticks;
}

bool wiim_state_toast_expired(uint32_t now_tick, uint32_t until_tick) {
    /* Equivalent to (int32_t)(until_tick - now_tick) <= 0 for all 32-bit tick pairs,
     * using pure unsigned wraparound arithmetic without signed conversion. */
    return (uint32_t)(now_tick - until_tick) <= 0x80000000U;
}

bool wiim_state_pending_expired(uint32_t now_tick, uint32_t queued_tick, uint32_t ttl_ticks) {
    return (uint32_t)(now_tick - queued_tick) > ttl_ticks;
}

uint32_t wiim_state_replay_delay_ms(bool has_persisted_cccds) {
    return has_persisted_cccds ? WIIM_REPLAY_DELAY_BONDED_MS : WIIM_REPLAY_DELAY_INITIAL_PAIR_MS;
}

uint8_t wiim_state_calc_hold_radius(
    uint32_t now_tick,
    uint32_t start_tick,
    uint32_t start_ticks,
    uint32_t end_ticks,
    uint8_t max_radius) {
    if(max_radius == 0U) {
        return 0U;
    }

    const uint32_t elapsed = (uint32_t)(now_tick - start_tick);
    if(elapsed < start_ticks) {
        return 0U;
    }
    if((end_ticks <= start_ticks) || (elapsed >= end_ticks)) {
        return max_radius;
    }

    const uint64_t dt = (uint64_t)(elapsed - start_ticks);
    const uint64_t span = (uint64_t)(end_ticks - start_ticks);
    uint64_t r = 1ULL + ((dt * (uint64_t)(max_radius - 1U)) / span);
    if(r > (uint64_t)max_radius) {
        r = (uint64_t)max_radius;
    }
    return (uint8_t)r;
}

uint8_t
    wiim_state_calc_linear_pct(uint32_t now_tick, uint32_t start_tick, uint32_t duration_ticks) {
    if(duration_ticks == 0U) {
        return 100U;
    }

    const uint32_t elapsed = (uint32_t)(now_tick - start_tick);
    if(elapsed >= duration_ticks) {
        return 100U;
    }

    uint64_t pct = ((uint64_t)elapsed * 100ULL) / (uint64_t)duration_ticks;
    if(pct > 100ULL) {
        pct = 100ULL;
    }
    return (uint8_t)pct;
}

uint32_t wiim_state_pair_mode_timeout_ms(WiimAutoSleepPreset preset) {
    return (wiim_peer_auto_sleep_timing(preset).disconnected_ms > 0U) ? WIIM_PAIR_MODE_SLEEP_MS :
                                                                        0U;
}

WiimSleepTransition
    wiim_state_eval_sleep_link_event(WiimSleepState current, WiimSleepLinkEvent event) {
    const WiimSleepTransition unchanged = {
        .next_state = current,
        .restore_backlight = false,
        .reset_activity_tick = false,
    };

    switch(current) {
    case WiimSleepNone:
        switch(event) {
        case WiimSleepEventAclConnected:
        case WiimSleepEventLinkReady:
        case WiimSleepEventLinkDisconnected:
        case WiimSleepEventNumericCompare:
            return (WiimSleepTransition){
                .next_state = WiimSleepNone,
                .restore_backlight = false,
                .reset_activity_tick = true,
            };
        default:
            return unchanged;
        }

    case WiimSleepConnectedStandby:
        switch(event) {
        case WiimSleepEventAclConnected:
            return (WiimSleepTransition){
                .next_state = WiimSleepDarkReconnect,
                .restore_backlight = false,
                .reset_activity_tick = true,
            };
        case WiimSleepEventLinkReady:
            return (WiimSleepTransition){
                .next_state = WiimSleepConnectedStandby,
                .restore_backlight = false,
                .reset_activity_tick = false,
            };
        case WiimSleepEventLinkDisconnected:
            return (WiimSleepTransition){
                .next_state = WiimSleepDarkReconnect,
                .restore_backlight = false,
                .reset_activity_tick = true,
            };
        case WiimSleepEventNumericCompare:
            return (WiimSleepTransition){
                .next_state = WiimSleepNone,
                .restore_backlight = true,
                .reset_activity_tick = true,
            };
        default:
            return unchanged;
        }

    case WiimSleepDarkReconnect:
        switch(event) {
        case WiimSleepEventAclConnected:
            return (WiimSleepTransition){
                .next_state = WiimSleepDarkReconnect,
                .restore_backlight = false,
                .reset_activity_tick = false,
            };
        case WiimSleepEventLinkReady:
            return (WiimSleepTransition){
                .next_state = WiimSleepConnectedStandby,
                .restore_backlight = false,
                .reset_activity_tick = true,
            };
        case WiimSleepEventLinkDisconnected:
            return (WiimSleepTransition){
                .next_state = WiimSleepDarkReconnect,
                .restore_backlight = false,
                .reset_activity_tick = false,
            };
        case WiimSleepEventNumericCompare:
            return (WiimSleepTransition){
                .next_state = WiimSleepNone,
                .restore_backlight = true,
                .reset_activity_tick = true,
            };
        default:
            return unchanged;
        }

    case WiimSleepDisconnectedRadioOff:
        switch(event) {
        case WiimSleepEventAclConnected:
            return (WiimSleepTransition){
                .next_state = WiimSleepDarkReconnect,
                .restore_backlight = false,
                .reset_activity_tick = true,
            };
        case WiimSleepEventLinkReady:
            return (WiimSleepTransition){
                .next_state = WiimSleepConnectedStandby,
                .restore_backlight = false,
                .reset_activity_tick = true,
            };
        case WiimSleepEventLinkDisconnected:
            return (WiimSleepTransition){
                .next_state = WiimSleepDisconnectedRadioOff,
                .restore_backlight = false,
                .reset_activity_tick = false,
            };
        case WiimSleepEventNumericCompare:
            return (WiimSleepTransition){
                .next_state = WiimSleepNone,
                .restore_backlight = true,
                .reset_activity_tick = true,
            };
        default:
            return unchanged;
        }

    default:
        return unchanged;
    }
}

WiimIdleSleepAction wiim_state_eval_idle_sleep(const WiimIdleSleepInput* in) {
    if(in == NULL) {
        return WiimIdleSleepActionNone;
    }
    if((in->sleep_state != WiimSleepNone) && (in->sleep_state != WiimSleepDarkReconnect)) {
        return WiimIdleSleepActionNone;
    }
    if(in->modal_active || in->hold_or_press_active) {
        return WiimIdleSleepActionNone;
    }

    if(in->connected) {
        if((in->sleep_state == WiimSleepNone) && !in->vol_or_timed_or_tap_active &&
           (in->connected_timeout_ticks > 0U) &&
           wiim_state_tick_elapsed(
               in->now_tick, in->last_activity_tick, in->connected_timeout_ticks)) {
            return WiimIdleSleepEnterStandby;
        }
        return WiimIdleSleepActionNone;
    }

    if(!in->link_active && !in->hci_link_active) {
        const bool pair_or_rebind = (!in->is_bonded || in->bond_lost_fallback);
        const uint32_t timeout_ticks = pair_or_rebind ? in->pair_mode_timeout_ticks :
                                                        in->disconnected_timeout_ticks;
        if((timeout_ticks > 0U) &&
           wiim_state_tick_elapsed(in->now_tick, in->last_activity_tick, timeout_ticks)) {
            return WiimIdleSleepEnterRadioSleep;
        }
    }

    return WiimIdleSleepActionNone;
}

bool wiim_state_should_enable_rebind_beacon(
    bool running,
    bool adv_grace_tracking,
    bool rebind_beacon_active,
    bool is_bonded,
    bool bond_lost_fallback,
    bool connected,
    bool link_active,
    bool hci_link_active,
    bool radio_sleeping,
    uint32_t now_tick,
    uint32_t adv_start_tick,
    uint32_t grace_ticks) {
    if(!running || !adv_grace_tracking || rebind_beacon_active) {
        return false;
    }
    if(!is_bonded || bond_lost_fallback || connected || link_active || hci_link_active ||
       radio_sleeping) {
        return false;
    }

    return wiim_state_tick_elapsed(now_tick, adv_start_tick, grace_ticks);
}

WiimBeaconPolicy wiim_state_eval_beacon_policy(
    bool should_keepalive,
    bool is_bonded,
    bool bond_lost_fallback,
    bool rebind_beacon_active) {
    if(!should_keepalive) {
        return WiimBeaconPolicyStop;
    }
    if(!is_bonded || bond_lost_fallback) {
        return WiimBeaconPolicyImmediate;
    }
    if(rebind_beacon_active) {
        return WiimBeaconPolicyGraceActive;
    }
    return WiimBeaconPolicyGraceWait;
}

bool wiim_state_should_swallow_wake_key(uint8_t page) {
    return (page != 0U);
}

bool wiim_state_should_accept_input_queue(uint32_t free_space, bool is_repeat, bool is_release) {
    if(free_space <= WIIM_QUEUE_RESERVE_CRITICAL) {
        return false;
    }
    if(is_repeat && (free_space <= WIIM_QUEUE_RESERVE_REPEAT)) {
        return false;
    }
    if(!is_release && (free_space <= WIIM_QUEUE_RESERVE_PRESS)) {
        return false;
    }
    return true;
}

WiimLedBaseMode wiim_state_eval_led_base(const WiimLedBaseInput* in) {
    if((in == NULL) || !in->running || in->exiting || (in->sleep_state != WiimSleepNone)) {
        return WiimLedBaseOff;
    }
    if(in->connected) {
        if(in->tx_hold_active) {
            return WiimLedBaseTxHold;
        }
        if(in->connect_confirm_active) {
            return WiimLedBaseConnectConfirm;
        }
        return WiimLedBaseOff;
    }
    if(in->resetting_ble) {
        return WiimLedBaseOff;
    }
    if(in->link_active) {
        return WiimLedBaseConnecting;
    }
    if(in->is_advertising) {
        if(!in->is_bonded || in->bond_lost_fallback || in->rebind_beacon_active) {
            return WiimLedBasePairMode;
        }
        return WiimLedBaseWaiting;
    }
    return WiimLedBaseOff;
}

bool wiim_state_should_emit_led_flash(
    bool running,
    bool exiting,
    WiimSleepState sleep_state,
    bool high_priority,
    bool has_prior_flash,
    uint32_t now_tick,
    uint32_t last_flash_tick,
    uint32_t min_gap_ticks,
    uint32_t dedup_gap_ticks) {
    if(!running || exiting || (sleep_state != WiimSleepNone)) {
        return false;
    }
    if(high_priority) {
        if((dedup_gap_ticks > 0U) && has_prior_flash &&
           !wiim_state_tick_elapsed(now_tick, last_flash_tick, dedup_gap_ticks)) {
            return false;
        }
        return true;
    }
    if(has_prior_flash && !wiim_state_tick_elapsed(now_tick, last_flash_tick, min_gap_ticks)) {
        return false;
    }
    return true;
}

uint32_t wiim_state_led_flash_holdoff_ms(WiimLedFlashKind kind, bool usb_power_active) {
    uint32_t flash_ms = 0U;
    switch(kind) {
    case WiimLedFlashTxTap:
    case WiimLedFlashBtPairDone:
    case WiimLedFlashQueued:
    case WiimLedFlashReject:
        flash_ms = 60U;
        break;
    case WiimLedFlashUnpair:
        flash_ms = 120U;
        break;
    case WiimLedFlashError:
        flash_ms = 180U;
        break;
    default:
        return 0U;
    }
    return flash_ms + (usb_power_active ? 115U : 15U);
}

WiimBondLostAction wiim_state_classify_bond_lost(bool current_link_gap_suppressed) {
    return current_link_gap_suppressed ? WiimBondLostActionSelfHealWipe :
                                         WiimBondLostActionSoftFallback;
}

WiimDisconnectAction wiim_state_eval_disconnect(
    bool pending_repair_local_wipe,
    bool was_suppressed,
    bool running,
    bool radio_alive,
    bool profile_alive,
    WiimSleepState sleep_state) {
    const bool radio_enabled_sleep = (sleep_state == WiimSleepNone) ||
                                     (sleep_state == WiimSleepConnectedStandby) ||
                                     (sleep_state == WiimSleepDarkReconnect);
    if(!running || !radio_alive || !profile_alive || !radio_enabled_sleep) {
        return WiimDisconnectActionNone;
    }
    if(pending_repair_local_wipe) {
        return WiimDisconnectActionRunRepairWipe;
    }
    if(was_suppressed) {
        return WiimDisconnectActionDelayAndRestartAdv;
    }
    return WiimDisconnectActionAdoptFirmwareAdv;
}

bool wiim_state_should_run_repair_wipe_fallback(
    bool running,
    bool exiting,
    bool pending_repair_local_wipe,
    uint32_t now_tick,
    uint32_t armed_tick,
    uint32_t fallback_ticks) {
    if(!running || exiting || !pending_repair_local_wipe) {
        return false;
    }
    return wiim_state_tick_elapsed(now_tick, armed_tick, fallback_ticks);
}

bool wiim_state_should_accept_repair_request(
    bool running,
    bool exiting,
    bool connected,
    bool link_active,
    bool link_encrypted,
    uint16_t active_conn_handle,
    uint16_t event_conn_handle) {
    return running && !exiting && connected && link_active && link_encrypted &&
           (event_conn_handle == active_conn_handle);
}

WiimSleepState wiim_state_sleep_after_local_wipe(
    WiimSleepState current,
    WiimLocalWipeReason reason,
    bool* restore_backlight_out) {
    bool restore = false;
    WiimSleepState next = current;

    const bool valid_sleep =
        (current == WiimSleepNone) || (current == WiimSleepConnectedStandby) ||
        (current == WiimSleepDisconnectedRadioOff) || (current == WiimSleepDarkReconnect);

    if(valid_sleep) {
        switch(reason) {
        case WiimLocalWipeUserUnpair:
            next = WiimSleepNone;
            restore = (current != WiimSleepNone);
            break;
        case WiimLocalWipeHostRepair:
        case WiimLocalWipeSuppressedBondLost:
            next = (current == WiimSleepNone) ? WiimSleepNone : WiimSleepDarkReconnect;
            restore = false;
            break;
        default:
            next = current;
            restore = false;
            break;
        }
    }

    if(restore_backlight_out != NULL) {
        *restore_backlight_out = restore;
    }
    return next;
}

bool wiim_state_should_keepalive_beacon(
    bool running,
    bool profile_alive,
    bool connected,
    bool link_active,
    bool hci_link_active,
    bool bt_advertising,
    bool primary_adv_live,
    WiimSleepState sleep_state) {
    if(!running || !profile_alive || connected || link_active || hci_link_active ||
       !bt_advertising || !primary_adv_live) {
        return false;
    }
    return (sleep_state == WiimSleepNone) || (sleep_state == WiimSleepDarkReconnect);
}

WiimAdvRecoveryAction wiim_state_eval_primary_adv_recovery(
    bool running,
    bool exiting,
    bool profile_alive,
    bool radio_alive,
    bool radio_active,
    bool connected,
    bool link_active,
    bool hci_link_active,
    bool bt_status_recoverable,
    bool primary_adv_live,
    bool resetting_ble,
    WiimSleepState sleep_state,
    bool wait_active,
    uint32_t now_tick,
    uint32_t wait_start_tick,
    uint32_t recovery_ticks) {
    const bool adv_sleep_ok = (sleep_state == WiimSleepNone) ||
                              (sleep_state == WiimSleepDarkReconnect);
    if(!running || exiting || !profile_alive || !radio_alive || !radio_active || connected ||
       link_active || hci_link_active || !bt_status_recoverable || primary_adv_live ||
       resetting_ble || !adv_sleep_ok) {
        return WiimAdvRecoveryReset;
    }
    if(!wait_active) {
        return WiimAdvRecoveryWait;
    }
    if(wiim_state_tick_elapsed(now_tick, wait_start_tick, recovery_ticks)) {
        return WiimAdvRecoveryPromote;
    }
    return WiimAdvRecoveryWait;
}
