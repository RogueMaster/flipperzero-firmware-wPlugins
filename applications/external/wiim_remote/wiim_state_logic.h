#pragma once

#include "wiim_peer_logic.h"

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define WIIM_REPLAY_DELAY_BONDED_MS       (250U)
#define WIIM_REPLAY_DELAY_INITIAL_PAIR_MS (1100U)
#define WIIM_QUEUE_RESERVE_CRITICAL       (3U)
#define WIIM_QUEUE_RESERVE_PRESS          (6U)
#define WIIM_QUEUE_RESERVE_REPEAT         (10U)
#define WIIM_PAIR_MODE_SLEEP_MS \
    (300000U) /* 5-minute safety timeout for unbonded / bond-lost ADV */
#define WIIM_LED_CONNECT_CONFIRM_MS    (500U)
#define WIIM_LED_FLASH_GAP_BATTERY_MS  (80U)
#define WIIM_LED_FLASH_GAP_USB_MS      (180U)
#define WIIM_LED_ERROR_DEDUP_GAP_MS    (300U)
#define WIIM_REPAIR_WIPE_FALLBACK_MS   (250U)
#define WIIM_SUPPRESSED_DISC_SETTLE_MS (5U)
#define WIIM_ADV_LIVE_RECOVERY_MS      (250U)

typedef enum {
    WiimSleepNone = 0,
    WiimSleepConnectedStandby =
        1, /* Backlight OFF, encrypted ACL alive ("Sleeping", filled BT pill) */
    WiimSleepDisconnectedRadioOff =
        2, /* Backlight OFF, ADV & beacon stopped ("Deep Sleep", hollow BT pill) */
    WiimSleepDarkReconnect =
        3, /* Backlight OFF, peer dropped while sleeping; ADV active ("Sleeping", hollow BT pill) */
} WiimSleepState;

typedef enum {
    WiimSleepEventAclConnected = 0, /* ACL up, link not yet encrypted/ready */
    WiimSleepEventLinkReady, /* Encrypted / pairing complete / ready link */
    WiimSleepEventLinkDisconnected, /* ACL dropped, unexpected radio off, or encryption lost */
    WiimSleepEventNumericCompare, /* Native OS PIN confirmation dialog requires backlight wake */
} WiimSleepLinkEvent;

typedef struct {
    WiimSleepState next_state;
    bool restore_backlight;
    bool reset_activity_tick;
} WiimSleepTransition;

typedef enum {
    WiimIdleSleepActionNone = 0,
    WiimIdleSleepEnterStandby,
    WiimIdleSleepEnterRadioSleep,
} WiimIdleSleepAction;

typedef struct {
    WiimSleepState sleep_state;
    bool modal_active;
    bool hold_or_press_active; /* ok_hold || lr_hold || back_hold || preset_press */
    bool connected;
    bool link_active;
    bool hci_link_active;
    bool is_bonded;
    bool bond_lost_fallback;
    bool vol_or_timed_or_tap_active;
    uint32_t now_tick;
    uint32_t last_activity_tick;
    uint32_t connected_timeout_ticks; /* 0 = disabled */
    uint32_t disconnected_timeout_ticks; /* 0 = disabled */
    uint32_t pair_mode_timeout_ticks; /* 0 = disabled (Auto Sleep Off); 300,000 ms ticks otherwise */
} WiimIdleSleepInput;

typedef enum {
    WiimBeaconPolicyStop = 0,
    WiimBeaconPolicyImmediate,
    WiimBeaconPolicyGraceWait,
    WiimBeaconPolicyGraceActive,
} WiimBeaconPolicy;

typedef enum {
    WiimLocalWipeUserUnpair = 0,
    WiimLocalWipeHostRepair = 1,
    WiimLocalWipeSuppressedBondLost = 2,
} WiimLocalWipeReason;

typedef enum {
    WiimBondLostActionSoftFallback =
        0, /* Unsuppressed link: firmware aci_gap_allow_rebond() valid */
    WiimBondLostActionSelfHealWipe =
        1, /* Suppressed link: connection_handle stale -> local wipe + Reset SHCI */
} WiimBondLostAction;

typedef enum {
    WiimDisconnectActionNone = 0, /* Radio sleep, stopping, or BT dead */
    WiimDisconnectActionRunRepairWipe = 1, /* Host Repair armed -> clean local bond wipe */
    WiimDisconnectActionDelayAndRestartAdv =
        2, /* Suppressed disconnect -> 5 ms settle + start ADV */
    WiimDisconnectActionAdoptFirmwareAdv =
        3, /* Unsuppressed disconnect -> adopt firmware auto-ADV */
} WiimDisconnectAction;

typedef enum {
    WiimAdvRecoveryReset = 0, /* Not eligible or already live -> clear wait timer */
    WiimAdvRecoveryWait = 1, /* Eligible, waiting for BtStatusAdvertising or recovery_ticks */
    WiimAdvRecoveryPromote =
        2, /* Continuous active ADV >= recovery_ticks -> promote primary_adv_live */
} WiimAdvRecoveryAction;

typedef enum {
    WiimLedBaseOff = 0,
    WiimLedBaseWaiting, /* 0..12 s bonded reconnect: LP5562 Blue 64 ms / 1024 ms */
    WiimLedBasePairMode, /* Open discovery / [PAIR]:  LP5562 Blue 112 ms / 1088 ms */
    WiimLedBaseConnecting, /* ACL handshake:            LP5562 Blue 64 ms / 192 ms */
    WiimLedBaseConnectConfirm, /* Awake newly connected:    Pure Green (G=255) for 500 ms */
    WiimLedBaseTxHold, /* Active Vol / 3.2 s hold:  Pure Cyan (G=255, B=255) */
} WiimLedBaseMode;

typedef enum {
    WiimLedFlashTxTap = 0, /* 60 ms Pure Cyan live user command press TX */
    WiimLedFlashBtPairDone, /* 60 ms Pure Green 3.2 s BT Audio Pair completion */
    WiimLedFlashQueued, /* 60 ms Pure Yellow offline command queued while bonded/linking */
    WiimLedFlashReject, /* 60 ms Pure Red offline command rejected (Not Paired / Connect First) */
    WiimLedFlashError, /* 180 ms (60/60/60 ms) double-pulse Pure Red link/pairing/unbind/watchdog error */
    WiimLedFlashUnpair, /* 120 ms Pure Magenta local Unpair Remote completion */
} WiimLedFlashKind;

typedef struct {
    bool running;
    bool exiting;
    WiimSleepState sleep_state;
    bool connected;
    bool link_active;
    bool is_advertising;
    bool is_bonded;
    bool bond_lost_fallback;
    bool rebind_beacon_active;
    bool tx_hold_active;
    bool connect_confirm_active;
    bool resetting_ble;
} WiimLedBaseInput;

bool wiim_state_is_link_ready(bool link_active, bool link_encrypted, bool bt_connected);

/* 32-bit wraparound-safe tick predicates */
bool wiim_state_tick_elapsed(uint32_t now_tick, uint32_t start_tick, uint32_t duration_ticks);
bool wiim_state_toast_expired(uint32_t now_tick, uint32_t until_tick);
bool wiim_state_pending_expired(uint32_t now_tick, uint32_t queued_tick, uint32_t ttl_ticks);

uint32_t wiim_state_replay_delay_ms(bool has_persisted_cccds);

/* Progressive 0..max_radius calculation (uses 64-bit intermediate math for overflow immunity):
 * elapsed < start_ticks -> 0; elapsed >= end_ticks -> max_radius;
 * start_ticks <= elapsed < end_ticks -> 1 + ((elapsed - start) * (max_radius - 1)) / (end - start). */
uint8_t wiim_state_calc_hold_radius(
    uint32_t now_tick,
    uint32_t start_tick,
    uint32_t start_ticks,
    uint32_t end_ticks,
    uint8_t max_radius);

/* Linear 0..100% progress for BT Audio Pair timed hold (duration_ticks == 0 -> 100%). */
uint8_t
    wiim_state_calc_linear_pct(uint32_t now_tick, uint32_t start_tick, uint32_t duration_ticks);

/* Returns WIIM_PAIR_MODE_SLEEP_MS (300,000 ms) for all active Auto Sleep presets,
 * and 0U strictly when preset == WiimAutoSleepOff. Invalid values clamp to default (45s -> 300,000 ms). */
uint32_t wiim_state_pair_mode_timeout_ms(WiimAutoSleepPreset preset);

WiimSleepTransition
    wiim_state_eval_sleep_link_event(WiimSleepState current, WiimSleepLinkEvent event);

WiimIdleSleepAction wiim_state_eval_idle_sleep(const WiimIdleSleepInput* in);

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
    uint32_t grace_ticks);

WiimBeaconPolicy wiim_state_eval_beacon_policy(
    bool should_keepalive,
    bool is_bonded,
    bool bond_lost_fallback,
    bool rebind_beacon_active);

/* Returns true for View 2 (Presets) and View 3 (System), false for View 1 (Media = 0). */
bool wiim_state_should_swallow_wake_key(uint8_t page);

bool wiim_state_should_accept_input_queue(uint32_t free_space, bool is_repeat, bool is_release);

/* Evaluates the 9-tier persistent optical base state:
 * 1) NULL / !running / exiting / sleep_state != WiimSleepNone -> Off
 * 2) connected && tx_hold_active -> TxHold
 * 3) connected && connect_confirm_active -> ConnectConfirm
 * 4) connected -> Off (connected-at-rest dark default)
 * 5) resetting_ble -> Off
 * 6) link_active -> Connecting
 * 7) is_advertising && (!is_bonded || bond_lost_fallback || rebind_beacon_active) -> PairMode
 * 8) is_advertising -> Waiting
 * 9) fallback (Radio Off / Unavailable) -> Off */
WiimLedBaseMode wiim_state_eval_led_base(const WiimLedBaseInput* in);

/* Evaluates whether a one-shot optical flash should be emitted at now_tick:
 * - Returns false unless running && !exiting && sleep_state == WiimSleepNone.
 * - Normal flashes (!high_priority): when has_prior_flash is true, requires
 *   min_gap_ticks to have elapsed since last_flash_tick (32-bit wraparound-safe).
 * - High-priority flashes (high_priority == true): bypass min_gap_ticks; suppressed
 *   only when dedup_gap_ticks > 0 && has_prior_flash && fewer than dedup_gap_ticks
 *   have elapsed since last_flash_tick (pass the prior error/same-burst flash state
 *   when dedup_gap_ticks > 0, e.g., WIIM_LED_ERROR_DEDUP_GAP_MS for WiimLedFlashError). */
bool wiim_state_should_emit_led_flash(
    bool running,
    bool exiting,
    WiimSleepState sleep_state,
    bool high_priority,
    bool has_prior_flash,
    uint32_t now_tick,
    uint32_t last_flash_tick,
    uint32_t min_gap_ticks,
    uint32_t dedup_gap_ticks);

/* Returns post-flash base-sync holdoff duration in milliseconds so wiim_sync_led()
 * never cuts off an in-flight one-shot flash before re-arming a base blink or hold glow:
 * flash_ms + (usb_power_active ? 115U : 15U), where flash_ms is 60 (TxTap/BtPairDone/Queued/Reject),
 * 120 (Unpair), 180 (Error), and returns 0U for invalid kinds. */
uint32_t wiim_state_led_flash_holdoff_ms(WiimLedFlashKind kind, bool usb_power_active);

/* Classifies ACI_GAP_BOND_LOST (0x0405):
 * - Suppressed link (connection_handle stale/0xFFFF): immediate local wipe + Reset SHCI.
 * - Unsuppressed link (connection_handle valid): soft fallback preserving firmware aci_gap_allow_rebond(). */
WiimBondLostAction wiim_state_classify_bond_lost(bool current_link_gap_suppressed);

/* Evaluates post-disconnect action on WiimBleLinkEventDisconnected:
 * - !running || !radio_alive || !profile_alive || sleep_state not in {None, ConnectedStandby, DarkReconnect} -> None
 * - pending_repair_local_wipe -> RunRepairWipe (takes precedence over was_suppressed)
 * - was_suppressed -> DelayAndRestartAdv (5 ms settle + restart ADV)
 * - otherwise -> AdoptFirmwareAdv */
WiimDisconnectAction wiim_state_eval_disconnect(
    bool pending_repair_local_wipe,
    bool was_suppressed,
    bool running,
    bool radio_alive,
    bool profile_alive,
    WiimSleepState sleep_state);

/* Evaluates whether the 250 ms fallback local wipe should fire when a host sent "Repair"
 * without closing the ACL (32-bit wraparound-safe). */
bool wiim_state_should_run_repair_wipe_fallback(
    bool running,
    bool exiting,
    bool pending_repair_local_wipe,
    uint32_t now_tick,
    uint32_t armed_tick,
    uint32_t fallback_ticks);

/* Gates 0xFCC2 "Repair" unbind handling on an active, encrypted link matching conn_handle. */
bool wiim_state_should_accept_repair_request(
    bool running,
    bool exiting,
    bool connected,
    bool link_active,
    bool link_encrypted,
    uint16_t active_conn_handle,
    uint16_t event_conn_handle);

/* Computes post-wipe sleep state and optional backlight-restore flag:
 * - WiimLocalWipeUserUnpair: wakes any valid sleep state to WiimSleepNone (restore = (current != WiimSleepNone)).
 * - WiimLocalWipeHostRepair / WiimLocalWipeSuppressedBondLost: preserves awake (WiimSleepNone) or
 *   dark sleep (ConnectedStandby/DisconnectedRadioOff/DarkReconnect -> DarkReconnect, restore = false).
 * - OOB current or reason fails safe: returns current unchanged with restore = false. */
WiimSleepState wiim_state_sleep_after_local_wipe(
    WiimSleepState current,
    WiimLocalWipeReason reason,
    bool* restore_backlight_out);

/* Evaluates whether extra-beacon keepalive is permitted:
 * Requires running && profile_alive && !connected && !link_active && !hci_link_active &&
 * bt_advertising && primary_adv_live && (sleep_state == WiimSleepNone || sleep_state == WiimSleepDarkReconnect).
 * Keeping primary_adv_live == false during GapStateStartingAdv (2) unconditionally blocks extra-beacon start. */
bool wiim_state_should_keepalive_beacon(
    bool running,
    bool profile_alive,
    bool connected,
    bool link_active,
    bool hci_link_active,
    bool bt_advertising,
    bool primary_adv_live,
    WiimSleepState sleep_state);

/* Evaluates bounded main-loop recovery for primary_adv_live when a BtStatusAdvertising
 * callback was dropped, deduplicated, or reordered while advertising is continuously active.
 * bt_status_recoverable must be true only for BtStatusAdvertising or BtStatusOff (never
 * BtStatusUnavailable or BtStatusConnected). 32-bit wraparound-safe. */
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
    uint32_t recovery_ticks);

#ifdef __cplusplus
}
#endif
