#include "wiim_ble_profile.h"
#include "wiim_peer_logic.h"
#include "wiim_protocol_logic.h"
#include "wiim_state_logic.h"
#include "wiim_ui.h"

#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_bt.h>
#include <furi_hal_power.h>
#include <bt/bt_service/bt.h>
#include <power/power_service/power.h>
#include <gui/gui.h>
#include <input/input.h>
#include <notification/notification.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>
#include <toolbox/saved_struct.h>

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#define TAG                             "WiimRemoteApp"
#define WIIM_BT_KEYS_STORAGE_NAME       ".wiim_bt.keys"
#define WIIM_KEYS_STAT_MAX_RETRIES      (3U)
#define WIIM_KEYS_STAT_RETRY_MS         (25U)
#define WIIM_BT_KEYS_MAX_VERIFY_PAYLOAD (4096U)

#define WIIM_PEER_STORAGE_NAME ".wiim_peer.dat"

// WiiM receivers dispatch non-volume HID keys on key-up (release report 0x00)
#define WIIM_TAP_HOLD_MS            (50U)
#define WIIM_TAP_FALLBACK_MS        (65U)
#define WIIM_VOL_HOLD_MAX_MS        (7000U)
// Hold Play/Pause >= 3s triggers WiiM receiver Bluetooth audio pairing mode
#define WIIM_BT_PAIR_HOLD_MS        (3200U)
#define WIIM_HOLD_FALLBACK_PAD_MS   (250U)
// Refresh fast advertising (80-100 ms) before BleGap's 60,000 ms drop to GapStateAdvLowPower
#define WIIM_ADV_REFRESH_MS         (48000U)
// Pure connectable ADV_IND grace window on bonded reconnect before auto-enabling Stage-1 discovery
#define WIIM_REBIND_BEACON_DELAY_MS (12000U)
// Concurrent Stage-1 discovery beacon (ADV_NONCONN_IND) interval in ms (>= 20 ms firmware min)
#define WIIM_EXTRA_BEACON_MIN_MS    (150U)
#define WIIM_EXTRA_BEACON_MAX_MS    (200U)
#define WIIM_EVENT_QUEUE_SIZE       (32U)

// First-press action buffering, unpair notify flush, and exit flush timings
#define WIIM_PENDING_TTL_MS            (12000U)
#define WIIM_UNPAIR_NOTIFY_FLUSH_MS    (80U)
#define WIIM_UNPAIR_NOTIFY_POLL_MS     (10U)
#define WIIM_EXIT_RELEASE_FLUSH_MS     (35U)
#define WIIM_EXIT_DISC_WAIT_MS         (800U)
#define WIIM_EXIT_DISC_POLL_MS         (10U)
#define WIIM_EXIT_NVM_SETTLE_MS        (100U)
#define WIIM_EXIT_RESTORE_MAX_ATTEMPTS (3U)
#define WIIM_EXIT_RESTORE_RETRY_MS     (50U)

// UI telemetry, deliberate 1000 ms hold thresholds, and calm notice timings
#define WIIM_BATTERY_POLL_MS    (2000U)
#define WIIM_HOLD_DURATION_MS   (1000U)
#define WIIM_OK_RADIAL_START_MS (120U)
#define WIIM_BACK_BAR_START_MS  (200U)
#define WIIM_NOTICE_TOAST_MS    (1200U)
#define WIIM_LOOP_ACTIVE_MS     (25U)
#define WIIM_LOOP_IDLE_MS       (100U)

// Exact 26-byte Gen 2 Stage-1 discovery ADV_NONCONN_IND payload:
// Satisfies Android WiiM Home raw-byte scanner (requires AD Type 0x03 Complete 16-bit UUID
// 0x1812 + AD Type 0xFF exact 2-byte "LP" 0x4C50 + Complete Local Name "WiiM Remote 2")
// while Flipper's primary connectable HID profile handles iOS discovery & WiiM Stage-2 pairing.
static const uint8_t wiim_stage1_beacon_data[] = {
    0x02,
    0x01,
    0x06, // Flags: LE Gen Disc | BR/EDR Not Supported
    0x03,
    0x03,
    0x12,
    0x18, // Complete 16-bit Service UUIDs: 0x1812 (HID)
    0x03,
    0xFF,
    WIIM_BLE_MFG_DATA_BYTE0,
    WIIM_BLE_MFG_DATA_BYTE1, // Manufacturer Specific Data: "LP"
    0x0E,
    0x09, // Complete Local Name (1 + 13 = 14 bytes)
    'W',
    'i',
    'i',
    'M',
    ' ',
    'R',
    'e',
    'm',
    'o',
    't',
    'e',
    ' ',
    '2',
};

_Static_assert(
    sizeof(wiim_stage1_beacon_data) == 26U,
    "Stage-1 discovery beacon payload must be 26 bytes");
_Static_assert(
    sizeof(wiim_stage1_beacon_data) == (13U + WIIM_BLE_ADV_NAME_LEN),
    "Stage-1 discovery beacon payload must match WIIM_BLE_ADV_NAME_LEN");
_Static_assert(
    sizeof(wiim_stage1_beacon_data) <= EXTRA_BEACON_MAX_DATA_SIZE,
    "Stage-1 discovery beacon exceeds EXTRA_BEACON_MAX_DATA_SIZE");

_Static_assert((uint8_t)WiimUiAutoSleep45s == (uint8_t)WiimAutoSleep45s, "AutoSleep45s mismatch");
_Static_assert((uint8_t)WiimUiAutoSleep15s == (uint8_t)WiimAutoSleep15s, "AutoSleep15s mismatch");
_Static_assert((uint8_t)WiimUiAutoSleep2m == (uint8_t)WiimAutoSleep2m, "AutoSleep2m mismatch");
_Static_assert((uint8_t)WiimUiAutoSleep5m == (uint8_t)WiimAutoSleep5m, "AutoSleep5m mismatch");
_Static_assert((uint8_t)WiimUiAutoSleepOff == (uint8_t)WiimAutoSleepOff, "AutoSleepOff mismatch");
_Static_assert(
    (uint8_t)WiimUiAutoSleepCount == (uint8_t)WiimAutoSleepCount,
    "AutoSleepCount mismatch");
_Static_assert(
    (uint8_t)WiimUiPageMedia == 0U,
    "WiimUiPageMedia must stay 0 for wake-swallow logic");
_Static_assert(
    WIIM_UI_POWER_UNPLUGGED == WIIM_BLE_POWER_STATUS_UNPLUGGED,
    "UI power unplugged constant mismatch");
_Static_assert(
    WIIM_UI_POWER_CHARGING == WIIM_BLE_POWER_STATUS_CHARGING,
    "UI power charging constant mismatch");
_Static_assert(WIIM_UI_POWER_FULL == WIIM_BLE_POWER_STATUS_FULL, "UI power full constant mismatch");

typedef enum {
    WiimHeaderConnected = 0, // Connected and active
    WiimHeaderStandby, // Connected standby or dark reconnect (Sleeping face)
    WiimHeaderSleeping, // Disconnected radio sleep
    WiimHeaderLinking, // ACL active, encrypting or pairing
    WiimHeaderAdvertising, // Advertising (pairing or reconnect)
    WiimHeaderOff, // Radio idle / off
    WiimHeaderUnavailable, // Radio stack unavailable
} WiimHeaderState;

typedef enum {
    WiimPendingNone = 0,
    WiimPendingConsumerTap,
    WiimPendingKeyboardTap,
} WiimPendingKind;

typedef enum {
    WiimTapReleaseNone = 0,
    WiimTapReleaseConsumer,
    WiimTapReleaseKeyboard,
} WiimTapReleaseKind;

typedef struct {
    WiimPendingKind kind;
    uint16_t code;
    const char* label;
    uint32_t queued_tick;
    uint8_t preset_slot; // 0 = non-preset, 1..8 = preset slot committed on actual TX
} WiimPendingAction;

typedef enum {
    WiimEventTypeInput = 0,
    WiimEventTypeHoldTimeout,
    WiimEventTypeBtStatus,
    WiimEventTypeBleLink,
    WiimEventTypeAdvRefresh,
    WiimEventTypeReplayPending,
    WiimEventTypeTapRelease,
    WiimEventTypePowerChanged,
} WiimEventType;

typedef struct {
    WiimEventType type;
    uint32_t gen;
    union {
        InputEvent input;
        BtStatus bt_status;
        WiimBleLinkEvent ble_link;
    } data;
} WiimEvent;

typedef enum {
    WiimHoldNone = 0,
    WiimHoldBtPair, // Consumer 0x00CD held for 3.2s
} WiimHoldKind;

_Static_assert(sizeof(WiimPeerRecord) == 12U, "WiimPeerRecord must be 12 bytes");
_Static_assert(
    __atomic_always_lock_free(sizeof(uint32_t), 0),
    "32-bit atomics must be lock-free on target");
_Static_assert(
    __atomic_always_lock_free(sizeof(bool), 0),
    "bool atomics must be lock-free on target");

typedef struct {
    uint8_t battery_pct;
    uint8_t power_status;
    uint8_t battery_adc;
} WiimPowerTelemetry;

typedef struct {
    bool captured;
    bool was_active;
    bool has_config;
    GapExtraBeaconConfig config;
    uint8_t data[EXTRA_BEACON_MAX_DATA_SIZE];
    uint8_t data_len;
} WiimSavedBeaconState;

typedef struct {
    Gui* gui;
    ViewPort* view_port;
    bool view_port_attached;
    FuriMutex* ui_mutex;
    WiimUiModel ui_model;
    WiimUiModel ui_shown;
    bool ui_shown_valid;
    FuriMessageQueue* event_queue;
    FuriTimer* hold_timer;
    FuriTimer* adv_refresh_timer;
    FuriTimer* replay_timer;
    FuriTimer* tap_release_timer;
    Storage* storage;
    Bt* bt;
    NotificationApp* notifications;
    Power* power;
    FuriPubSubSubscription* power_sub;
    FuriHalBleProfileBase* ble_profile;
    volatile bool profile_alive;
    bool ble_profile_ever_started;
    WiimBleProfileParams profile_params;

    WiimSavedBeaconState saved_beacon;
    bool extra_beacon_ours_active;
    bool extra_beacon_ours_disabled;
    bool extra_beacon_mutex_poisoned;

    bool is_bonded;
    bool has_persisted_cccds;
    bool bond_lost_fallback;
    bool numeric_compare_fallback;
    bool adv_grace_tracking;
    uint32_t adv_start_tick;
    bool rebind_beacon_active;
    bool current_link_gap_suppressed;
    bool pending_repair_local_wipe;
    uint32_t pending_repair_wipe_tick;
    bool primary_adv_live;
    bool primary_adv_wait_active;
    uint32_t primary_adv_wait_start_tick;
    WiimPeerRecord peer_record;
    bool peer_record_persisted_v2;
    bool pending_peer_valid;
    uint8_t pending_peer_addr_type;
    uint8_t pending_peer_addr[6];

    BtStatus bt_status;
    bool bt_connected;
    bool link_active;
    bool link_encrypted;
    uint16_t conn_handle;
    volatile bool hci_link_active;
    volatile uint32_t profile_gen;
    volatile uint32_t hold_timer_gen;
    volatile uint32_t adv_timer_gen;
    volatile uint32_t replay_timer_gen;
    volatile uint32_t tap_timer_gen;
    WiimHeaderState header_state;

    WiimSleepState sleep_state;
    WiimAutoSleepPreset auto_sleep_preset;
    uint32_t last_activity_tick;
    WiimLedBaseMode led_applied;
    bool led_connect_confirm_active;
    uint32_t led_connect_confirm_until_tick;
    bool led_holdoff_active;
    uint32_t led_holdoff_until_tick;
    bool led_flash_seen;
    uint32_t led_last_flash_tick;
    bool led_error_flash_seen;
    uint32_t led_last_error_flash_tick;
    bool backlight_off_by_sleep;
    bool sleep_swallow_key_active;
    InputKey sleep_swallow_key;
    bool wake_consume_back_short;
    WiimPendingAction pending_action;

    uint8_t battery_pct;
    uint8_t power_status;
    uint8_t battery_adc;
    uint32_t last_battery_tick;
    bool battery_sampled;
    uint8_t vendor_last_tx_pct;
    uint8_t vendor_last_tx_power_status;
    bool vendor_telemetry_tx_valid;
    volatile bool power_dirty;

    bool connected;
    bool running;
    bool exiting;
    WiimUiPage page;
    bool preset_bank_high; // false = Presets 1-4, true = Hidden Presets 5-8
    bool preset_bank_dirty; // true when preset_bank_high differs from persisted ui_prefs
    uint8_t last_preset; // 0 = none, 1..8 = last triggered preset slot
    uint8_t sys_cursor; // 0 .. WiimUiSysCount - 1
    bool vol_up_held;
    bool vol_down_held;
    uint32_t vol_hold_start_tick;
    WiimTapReleaseKind pending_tap_release;
    uint32_t tap_press_tick;
    WiimHoldKind active_hold;
    uint32_t hold_start_tick;
    uint32_t hold_duration_ms;

    uint8_t held_dirs_mask;
    bool ok_hold_active;
    bool ok_hold_fired;
    uint32_t ok_hold_start_tick;
    bool lr_hold_active;
    bool lr_hold_fired;
    InputKey lr_hold_key;
    uint32_t lr_hold_start_tick;
    bool preset_press_active;
    InputKey preset_press_key;
    bool back_hold_active;
    uint32_t back_hold_start_tick;
    WiimUiAltGlyph alt_glyph;

    bool confirm_unpair_open;
    bool resetting_ble;

    char last_action[WIIM_UI_ACTION_MAX_LEN];
    uint32_t action_toast_until_tick;
    bool action_toast_active;
} WiimRemoteApp;

static const NotificationSequence wiim_seq_haptic_tick = {
    &message_vibro_on,
    &message_delay_10,
    &message_vibro_off,
    NULL,
};

static void wiim_haptic_tick(WiimRemoteApp* app) {
    if(app && app->notifications) {
        notification_message(app->notifications, &wiim_seq_haptic_tick);
    }
}

/* Autonomous LP5562 hardware blinks (exact 16 ms slow-prescaler multiples) and
 * flash-resident delay primitives for the full-255 optical palette (API 88.2). */
static const NotificationMessage wiim_msg_blink_waiting = {
    .type = NotificationMessageTypeLedBlinkStart,
    .data.led_blink =
        {
            .on_time = 64U,
            .period = 1024U,
            .color = LightBlue,
        },
};
static const NotificationMessage wiim_msg_blink_pair = {
    .type = NotificationMessageTypeLedBlinkStart,
    .data.led_blink =
        {
            .on_time = 112U,
            .period = 1088U,
            .color = LightBlue,
        },
};
static const NotificationMessage wiim_msg_blink_connecting = {
    .type = NotificationMessageTypeLedBlinkStart,
    .data.led_blink =
        {
            .on_time = 64U,
            .period = 192U,
            .color = LightBlue,
        },
};
static const NotificationMessage wiim_msg_delay_60 = {
    .type = NotificationMessageTypeDelay,
    .data.delay.length = 60U,
};
static const NotificationMessage wiim_msg_delay_120 = {
    .type = NotificationMessageTypeDelay,
    .data.delay.length = 120U,
};

/* Base optical states (0 ms blocking, foreground notification layer only, 100% full-255).
 * Direct-PWM latches start with &message_blink_stop to disengage LP5562 Engine 2 mux. */
static const NotificationSequence wiim_seq_led_waiting = {
    &wiim_msg_blink_waiting,
    &message_do_not_reset,
    NULL,
};
static const NotificationSequence wiim_seq_led_pair_mode = {
    &wiim_msg_blink_pair,
    &message_do_not_reset,
    NULL,
};
static const NotificationSequence wiim_seq_led_connecting = {
    &wiim_msg_blink_connecting,
    &message_do_not_reset,
    NULL,
};
static const NotificationSequence wiim_seq_led_connect_confirm = {
    &message_blink_stop,
    &message_red_0,
    &message_green_255,
    &message_blue_0,
    &message_do_not_reset,
    NULL,
};
static const NotificationSequence wiim_seq_led_tx_hold = {
    &message_blink_stop,
    &message_red_0,
    &message_green_255,
    &message_blue_255,
    &message_do_not_reset,
    NULL,
};

/* Ephemeral one-shot flash sequences (100% full-255, auto-reset to OFF / OS charging layer;
 * &message_blink_stop at index 0 guarantees LP5562 mux safety from any prior blink). */
static const NotificationSequence wiim_seq_flash_tx_tap = {
    &message_blink_stop,
    &message_red_0,
    &message_green_255,
    &message_blue_255,
    &wiim_msg_delay_60,
    NULL,
};
static const NotificationSequence wiim_seq_flash_bt_pair_done = {
    &message_blink_stop,
    &message_red_0,
    &message_green_255,
    &message_blue_0,
    &wiim_msg_delay_60,
    NULL,
};
static const NotificationSequence wiim_seq_flash_queued = {
    &message_blink_stop,
    &message_red_255,
    &message_green_255,
    &message_blue_0,
    &wiim_msg_delay_60,
    NULL,
};
static const NotificationSequence wiim_seq_flash_reject = {
    &message_blink_stop,
    &message_red_255,
    &message_green_0,
    &message_blue_0,
    &wiim_msg_delay_60,
    NULL,
};
static const NotificationSequence wiim_seq_flash_error = {
    &message_blink_stop,
    &message_red_255,
    &message_green_0,
    &message_blue_0,
    &wiim_msg_delay_60,
    &message_red_0,
    &wiim_msg_delay_60,
    &message_red_255,
    &wiim_msg_delay_60,
    NULL,
};
static const NotificationSequence wiim_seq_flash_unpair = {
    &message_blink_stop,
    &message_red_255,
    &message_green_0,
    &message_blue_255,
    &wiim_msg_delay_120,
    NULL,
};

static void wiim_sync_led(WiimRemoteApp* app) {
    if(!app || !app->notifications) {
        return;
    }

    const uint32_t now = furi_get_tick();
    const bool tx_hold_active = app->vol_up_held || app->vol_down_held ||
                                (app->active_hold != WiimHoldNone);

    if(!app->running || app->exiting || (app->sleep_state != WiimSleepNone)) {
        app->led_connect_confirm_active = false;
        app->led_holdoff_active = false;
    } else if(tx_hold_active || app->resetting_ble) {
        app->led_connect_confirm_active = false;
    } else if(
        app->led_connect_confirm_active &&
        wiim_state_toast_expired(now, app->led_connect_confirm_until_tick)) {
        app->led_connect_confirm_active = false;
    }

    if(app->led_holdoff_active && wiim_state_toast_expired(now, app->led_holdoff_until_tick)) {
        app->led_holdoff_active = false;
    }

    const WiimLedBaseInput in = {
        .running = app->running,
        .exiting = app->exiting,
        .sleep_state = app->sleep_state,
        .connected = app->connected,
        .link_active = app->link_active,
        .is_advertising = (app->header_state == WiimHeaderAdvertising),
        .is_bonded = app->is_bonded,
        .bond_lost_fallback = app->bond_lost_fallback,
        .rebind_beacon_active = app->rebind_beacon_active,
        .tx_hold_active = tx_hold_active,
        .connect_confirm_active = app->led_connect_confirm_active,
        .resetting_ble = app->resetting_ble,
    };
    const WiimLedBaseMode desired = wiim_state_eval_led_base(&in);

    if(desired == WiimLedBaseOff) {
        if(app->led_applied != WiimLedBaseOff) {
            notification_message(app->notifications, &sequence_blink_stop);
            app->led_applied = WiimLedBaseOff;
        }
        return;
    }

    if(app->led_holdoff_active || (desired == app->led_applied)) {
        return;
    }

    const NotificationSequence* seq = NULL;
    switch(desired) {
    case WiimLedBaseWaiting:
        seq = &wiim_seq_led_waiting;
        break;
    case WiimLedBasePairMode:
        seq = &wiim_seq_led_pair_mode;
        break;
    case WiimLedBaseConnecting:
        seq = &wiim_seq_led_connecting;
        break;
    case WiimLedBaseConnectConfirm:
        seq = &wiim_seq_led_connect_confirm;
        break;
    case WiimLedBaseTxHold:
        seq = &wiim_seq_led_tx_hold;
        break;
    case WiimLedBaseOff:
    default:
        return;
    }

    notification_message(app->notifications, seq);
    app->led_applied = desired;
}

static void wiim_led_flash(WiimRemoteApp* app, WiimLedFlashKind kind) {
    if(!app || !app->notifications) {
        return;
    }

    if(kind == WiimLedFlashTxTap) {
        app->led_connect_confirm_active = false;
    }

    const NotificationSequence* seq = NULL;
    bool high_priority = false;
    uint32_t dedup_gap_ticks = 0U;
    bool has_prior_flash = app->led_flash_seen;
    uint32_t last_flash_tick = app->led_last_flash_tick;

    switch(kind) {
    case WiimLedFlashTxTap:
        seq = &wiim_seq_flash_tx_tap;
        break;
    case WiimLedFlashBtPairDone:
        seq = &wiim_seq_flash_bt_pair_done;
        high_priority = true;
        break;
    case WiimLedFlashQueued:
        seq = &wiim_seq_flash_queued;
        break;
    case WiimLedFlashReject:
        seq = &wiim_seq_flash_reject;
        break;
    case WiimLedFlashError:
        seq = &wiim_seq_flash_error;
        high_priority = true;
        dedup_gap_ticks = furi_ms_to_ticks(WIIM_LED_ERROR_DEDUP_GAP_MS);
        has_prior_flash = app->led_error_flash_seen;
        last_flash_tick = app->led_last_error_flash_tick;
        break;
    case WiimLedFlashUnpair:
        seq = &wiim_seq_flash_unpair;
        high_priority = true;
        break;
    default:
        return;
    }

    const uint32_t now = furi_get_tick();
    const bool usb_power_active = (app->power_status != WIIM_UI_POWER_UNPLUGGED);
    const uint32_t min_gap_ticks = furi_ms_to_ticks(
        usb_power_active ? WIIM_LED_FLASH_GAP_USB_MS : WIIM_LED_FLASH_GAP_BATTERY_MS);

    if(!wiim_state_should_emit_led_flash(
           app->running,
           app->exiting,
           app->sleep_state,
           high_priority,
           has_prior_flash,
           now,
           last_flash_tick,
           min_gap_ticks,
           dedup_gap_ticks)) {
        return;
    }

    notification_message(app->notifications, seq);
    app->led_applied = WiimLedBaseOff;
    app->led_flash_seen = true;
    app->led_last_flash_tick = now;
    if(kind == WiimLedFlashError) {
        app->led_error_flash_seen = true;
        app->led_last_error_flash_tick = now;
    }

    const uint32_t holdoff_ms = wiim_state_led_flash_holdoff_ms(kind, usb_power_active);
    if(holdoff_ms > 0U) {
        const uint32_t until_tick = now + furi_ms_to_ticks(holdoff_ms);
        if(!app->led_holdoff_active ||
           wiim_state_toast_expired(until_tick, app->led_holdoff_until_tick)) {
            app->led_holdoff_until_tick = until_tick;
        }
        app->led_holdoff_active = true;
    }
}

static void wiim_set_last_action(WiimRemoteApp* app, const char* text) {
    snprintf(app->last_action, sizeof(app->last_action), "%s", text ? text : "");
    app->action_toast_until_tick = furi_get_tick() + furi_ms_to_ticks(WIIM_NOTICE_TOAST_MS);
    app->action_toast_active = (app->last_action[0] != '\0');
}

static void wiim_restore_sleep_backlight(WiimRemoteApp* app) {
    if(app->backlight_off_by_sleep) {
        app->backlight_off_by_sleep = false;
        notification_message(app->notifications, &sequence_display_backlight_on);
    }
}

static void wiim_clear_ui_press_state(WiimRemoteApp* app) {
    app->held_dirs_mask = 0U;
    app->ok_hold_active = false;
    app->ok_hold_fired = false;
    app->lr_hold_active = false;
    app->lr_hold_fired = false;
    app->lr_hold_key = InputKeyUp;
    app->preset_press_active = false;
    app->preset_press_key = InputKeyUp;
    app->alt_glyph = WiimUiAltNone;
}

static uint8_t wiim_dir_bit_for_key(InputKey key) {
    switch(key) {
    case InputKeyUp:
        return WiimUiDirBitUp;
    case InputKeyDown:
        return WiimUiDirBitDown;
    case InputKeyLeft:
        return WiimUiDirBitLeft;
    case InputKeyRight:
        return WiimUiDirBitRight;
    default:
        return 0U;
    }
}

static void wiim_probe_bt_keys_state(
    WiimRemoteApp* app,
    bool* needs_clean_key_store_out,
    bool* stat_error_out) {
    bool needs_clean_store = false;
    bool stat_error = false;
    bool bonded = false;
    bool has_cccds = false;

    FileInfo info = {0};
    const char* keys_path = APP_DATA_PATH(WIIM_BT_KEYS_STORAGE_NAME);
    FS_Error stat_err = storage_common_stat(app->storage, keys_path, &info);
    for(uint8_t attempt = 0U;
        stat_err != FSE_OK && stat_err != FSE_NOT_EXIST && attempt < WIIM_KEYS_STAT_MAX_RETRIES;
        attempt++) {
        furi_delay_ms(WIIM_KEYS_STAT_RETRY_MS);
        stat_err = storage_common_stat(app->storage, keys_path, &info);
    }

    if(stat_err == FSE_NOT_EXIST) {
        needs_clean_store = true;
    } else if(stat_err == FSE_OK) {
        uint8_t magic = 0;
        uint8_t version = 0;
        size_t payload_size = 0;
        const bool meta_ok = saved_struct_get_metadata(keys_path, &magic, &version, &payload_size);
        const WiimKeysProbeResult probe =
            wiim_peer_classify_keys_metadata(meta_ok, magic, version, payload_size);
        if(!probe.valid) {
            FURI_LOG_W(
                TAG,
                "Invalid or truncated %s metadata (ok=%u, magic=0x%02X, ver=%u, size=%u); "
                "reinitializing clean key store",
                WIIM_BT_KEYS_STORAGE_NAME,
                (unsigned)meta_ok,
                (unsigned)magic,
                (unsigned)version,
                (unsigned)payload_size);
            needs_clean_store = probe.needs_clean_store;
        } else if(probe.future_version) {
            FURI_LOG_I(
                TAG,
                "Preserving unrecognized future %s version %u (size=%u) without wipe",
                WIIM_BT_KEYS_STORAGE_NAME,
                (unsigned)version,
                (unsigned)payload_size);
            bonded = probe.is_bonded;
            has_cccds = probe.has_persisted_cccds;
        } else {
            bool payload_ok = true;
            if(payload_size >= WIIM_BT_KEYS_MIN_V1_PAYLOAD &&
               payload_size <= WIIM_BT_KEYS_MAX_VERIFY_PAYLOAD) {
                uint8_t* verify_buf = malloc(payload_size);
                if(verify_buf != NULL) {
                    payload_ok =
                        saved_struct_load(keys_path, verify_buf, payload_size, magic, version);
                    if(!payload_ok) {
                        furi_delay_ms(WIIM_KEYS_STAT_RETRY_MS);
                        payload_ok =
                            saved_struct_load(keys_path, verify_buf, payload_size, magic, version);
                    }
                    volatile uint8_t* p = (volatile uint8_t*)verify_buf;
                    for(size_t i = 0U; i < payload_size; i++) {
                        p[i] = 0U;
                    }
                    free(verify_buf);
                }
            }
            if(!payload_ok) {
                FileInfo check_info = {0};
                if(storage_common_stat(app->storage, keys_path, &check_info) == FSE_OK) {
                    FURI_LOG_W(
                        TAG,
                        "Corrupt %s payload checksum (ver=%u, size=%u); reinitializing clean key store",
                        WIIM_BT_KEYS_STORAGE_NAME,
                        (unsigned)version,
                        (unsigned)payload_size);
                    needs_clean_store = true;
                } else {
                    stat_error = true;
                    FURI_LOG_W(
                        TAG,
                        "Transient read error verifying %s checksum; skipping destructive wipe",
                        WIIM_BT_KEYS_STORAGE_NAME);
                }
            } else {
                bonded = probe.is_bonded;
                has_cccds = probe.has_persisted_cccds;
            }
        }
    } else {
        stat_error = true;
        FURI_LOG_W(
            TAG,
            "Transient stat error (%d) probing %s after %u retries; skipping destructive wipe",
            (int)stat_err,
            WIIM_BT_KEYS_STORAGE_NAME,
            (unsigned)WIIM_KEYS_STAT_MAX_RETRIES);
    }

    app->is_bonded = bonded;
    app->has_persisted_cccds = has_cccds;
    if(needs_clean_key_store_out) {
        *needs_clean_key_store_out = needs_clean_store;
    }
    if(stat_error_out) {
        *stat_error_out = stat_error;
    }
}

static bool wiim_save_peer_record(WiimRemoteApp* app) {
    if(app->peer_record.auto_sleep_preset >= (uint8_t)WiimAutoSleepCount) {
        app->peer_record.auto_sleep_preset = (uint8_t)WiimAutoSleep45s;
    }
    wiim_peer_set_bank_pref(&app->peer_record, app->preset_bank_high);
    const bool ok = saved_struct_save(
        APP_DATA_PATH(WIIM_PEER_STORAGE_NAME),
        &app->peer_record,
        sizeof(app->peer_record),
        WIIM_PEER_STORAGE_MAGIC,
        WIIM_PEER_STORAGE_VERSION);
    if(ok) {
        app->peer_record_persisted_v2 = true;
        app->preset_bank_dirty = false;
    } else {
        FURI_LOG_W(TAG, "Failed to persist %s", WIIM_PEER_STORAGE_NAME);
    }
    return ok;
}

static void wiim_load_peer_record(
    WiimRemoteApp* app,
    bool* needs_clean_key_store_inout,
    bool keys_stat_error) {
    memset(&app->peer_record, 0, sizeof(app->peer_record));
    app->peer_record_persisted_v2 = false;
    app->bond_lost_fallback = false;
    app->auto_sleep_preset = WiimAutoSleep45s;
    app->preset_bank_high = false;
    app->preset_bank_dirty = false;

    bool needs_clean_store = needs_clean_key_store_inout ? *needs_clean_key_store_inout : false;
    bool loaded_record = false;
    bool need_persist = false;
    FileInfo info = {0};
    const char* peer_path = APP_DATA_PATH(WIIM_PEER_STORAGE_NAME);
    FS_Error peer_stat_err = storage_common_stat(app->storage, peer_path, &info);
    for(uint8_t attempt = 0U; peer_stat_err != FSE_OK && peer_stat_err != FSE_NOT_EXIST &&
                              attempt < WIIM_KEYS_STAT_MAX_RETRIES;
        attempt++) {
        furi_delay_ms(WIIM_KEYS_STAT_RETRY_MS);
        peer_stat_err = storage_common_stat(app->storage, peer_path, &info);
    }

    if(peer_stat_err == FSE_OK) {
        uint8_t magic = 0U;
        uint8_t version = 0U;
        size_t payload_size = 0U;
        const bool meta_ok = saved_struct_get_metadata(peer_path, &magic, &version, &payload_size);
        if(meta_ok && magic == WIIM_PEER_STORAGE_MAGIC && version == WIIM_PEER_STORAGE_VERSION) {
            if(saved_struct_load(
                   peer_path,
                   &app->peer_record,
                   sizeof(app->peer_record),
                   WIIM_PEER_STORAGE_MAGIC,
                   WIIM_PEER_STORAGE_VERSION)) {
                loaded_record = true;
                app->peer_record_persisted_v2 = true;
                const WiimPeerNormalizeResult norm = wiim_peer_normalize_v2(
                    &app->peer_record, app->is_bonded, needs_clean_store, keys_stat_error);
                app->bond_lost_fallback = norm.bond_lost_fallback;
                app->auto_sleep_preset = norm.auto_sleep_preset;
                app->preset_bank_high = norm.preset_bank_high;
                app->preset_bank_dirty = false;
                if(norm.need_persist) {
                    need_persist = true;
                }
            } else {
                FURI_LOG_W(
                    TAG,
                    "Corrupt v%u %s payload (size=%u); resetting peer preferences while preserving bond",
                    (unsigned)version,
                    WIIM_PEER_STORAGE_NAME,
                    (unsigned)payload_size);
                memset(&app->peer_record, 0, sizeof(app->peer_record));
                const WiimPeerFallbackResult fb = wiim_peer_eval_corrupt_or_unknown(
                    true, WIIM_PEER_STORAGE_MAGIC, version, app->is_bonded, keys_stat_error);
                if(fb.clear_persisted_cccds) {
                    app->has_persisted_cccds = false;
                }
                if(fb.need_persist) {
                    need_persist = true;
                }
            }
        } else if(
            meta_ok && magic == WIIM_PEER_STORAGE_MAGIC &&
            version == WIIM_PEER_STORAGE_VERSION_V1) {
            // One-time v1 -> v2 upgrade: preserve auto_sleep_preset, normalize exit flags,
            // drop legacy peer address, save v2 record, and wipe incompatible v1 GATT cache once.
            WiimPeerRecord v1_record;
            memset(&v1_record, 0, sizeof(v1_record));
            if(saved_struct_load(
                   peer_path,
                   &v1_record,
                   sizeof(v1_record),
                   WIIM_PEER_STORAGE_MAGIC,
                   WIIM_PEER_STORAGE_VERSION_V1)) {
                const WiimPeerNormalizeResult upg =
                    wiim_peer_upgrade_v1_to_v2(&v1_record, &app->peer_record);
                app->auto_sleep_preset = upg.auto_sleep_preset;
                app->bond_lost_fallback = upg.bond_lost_fallback;
                app->preset_bank_high = upg.preset_bank_high;
                app->preset_bank_dirty = false;
                loaded_record = true;
            }
            if(!keys_stat_error) {
                FURI_LOG_I(
                    TAG,
                    "Upgrading %s v1 -> v2 (flags=0x%02X, auto_sleep=%u); scheduling clean key-store migration",
                    WIIM_PEER_STORAGE_NAME,
                    (unsigned)app->peer_record.flags,
                    (unsigned)app->peer_record.auto_sleep_preset);
                app->is_bonded = false;
                app->has_persisted_cccds = false;
                needs_clean_store = true;
                need_persist = true;
            } else {
                FURI_LOG_W(
                    TAG,
                    "Deferring %s v1 -> v2 migration while %s stat is unavailable",
                    WIIM_PEER_STORAGE_NAME,
                    WIIM_BT_KEYS_STORAGE_NAME);
            }
        } else {
            const WiimPeerFallbackResult fb = wiim_peer_eval_corrupt_or_unknown(
                meta_ok, magic, version, app->is_bonded, keys_stat_error);
            FURI_LOG_W(
                TAG,
                "Unexpected %s metadata (ok=%u, magic=0x%02X, ver=%u, size=%u); "
                "preserving bond and using v2 defaults (persist=%u)",
                WIIM_PEER_STORAGE_NAME,
                (unsigned)meta_ok,
                (unsigned)magic,
                (unsigned)version,
                (unsigned)payload_size,
                (unsigned)fb.need_persist);
            if(fb.clear_persisted_cccds) {
                app->has_persisted_cccds = false;
            }
            if(fb.need_persist) {
                need_persist = true;
            }
        }
    } else if(peer_stat_err == FSE_NOT_EXIST) {
        if(!keys_stat_error) {
            if(app->is_bonded) {
                // Bonded key store exists without a v2 peer-preference marker: treat as
                // legacy v1 build upgrade and run clean one-time migration.
                FURI_LOG_I(
                    TAG,
                    "Bonded %s found without v2 %s; migrating to clean v2 key store",
                    WIIM_BT_KEYS_STORAGE_NAME,
                    WIIM_PEER_STORAGE_NAME);
                app->is_bonded = false;
                app->has_persisted_cccds = false;
                needs_clean_store = true;
            }
            // Write an initial v2 peer record on clean-store or unbonded boots so
            // subsequent launches recognize the store as already v2.
            need_persist = true;
        }
    } else {
        FURI_LOG_W(
            TAG,
            "Transient stat error (%d) probing %s after %u retries; preserving existing key store",
            (int)peer_stat_err,
            WIIM_PEER_STORAGE_NAME,
            (unsigned)WIIM_KEYS_STAT_MAX_RETRIES);
    }

    if(!loaded_record) {
        // Default silent supervision-timeout exit ON (still gated by has_persisted_cccds >= 200
        // so the initial post-pairing session performs one clean explicit disconnect).
        wiim_peer_init_defaults(&app->peer_record, WiimAutoSleep45s, false);
        app->bond_lost_fallback = false;
        app->auto_sleep_preset = WiimAutoSleep45s;
        app->preset_bank_high = false;
        app->preset_bank_dirty = false;
    }

    if(need_persist) {
        wiim_save_peer_record(app);
    }
    if(needs_clean_key_store_inout) {
        *needs_clean_key_store_inout = needs_clean_store;
    }
}

static inline bool wiim_profile_is_alive(const WiimRemoteApp* app) {
    return (app->ble_profile != NULL) && __atomic_load_n(&app->profile_alive, __ATOMIC_ACQUIRE);
}

static inline bool wiim_hci_link_active(const WiimRemoteApp* app) {
    return __atomic_load_n(&app->hci_link_active, __ATOMIC_SEQ_CST);
}

static void wiim_profile_prepare_stop(WiimRemoteApp* app) {
    if(wiim_profile_is_alive(app)) {
        wiim_ble_begin_stop(app->ble_profile);
    }
    __atomic_store_n(&app->profile_alive, false, __ATOMIC_RELEASE);
    app->ble_profile = NULL;
}

static void wiim_refresh_cccd_state(WiimRemoteApp* app) {
    FileInfo info = {0};
    const char* keys_path = APP_DATA_PATH(WIIM_BT_KEYS_STORAGE_NAME);
    const FS_Error stat_err = storage_common_stat(app->storage, keys_path, &info);
    if(stat_err == FSE_NOT_EXIST) {
        app->is_bonded = false;
        app->has_persisted_cccds = false;
        return;
    }
    if(stat_err != FSE_OK) {
        return;
    }

    uint8_t magic = 0;
    uint8_t version = 0;
    size_t payload_size = 0;
    const bool meta_ok = saved_struct_get_metadata(keys_path, &magic, &version, &payload_size);
    const WiimKeysProbeResult probe =
        wiim_peer_classify_keys_metadata(meta_ok, magic, version, payload_size);
    app->is_bonded = probe.is_bonded;
    app->has_persisted_cccds = probe.has_persisted_cccds;
}

static void wiim_sync_timeout_exit_mode(WiimRemoteApp* app) {
    if(!wiim_profile_is_alive(app)) return;
    const bool enabled = wiim_peer_should_arm_timeout_exit(
        app->is_bonded,
        app->has_persisted_cccds,
        app->bond_lost_fallback,
        app->numeric_compare_fallback);
    wiim_ble_set_timeout_exit_mode(
        app->ble_profile,
        enabled,
        app->peer_record.has_addr != 0U,
        app->peer_record.addr_type,
        app->peer_record.addr);
}

static void wiim_commit_pending_peer(WiimRemoteApp* app) {
    app->is_bonded = true;
    app->adv_grace_tracking = false;
    app->rebind_beacon_active = false;

    bool recover_numeric_compare = false;
    if(app->numeric_compare_fallback) {
        app->numeric_compare_fallback = false;
        recover_numeric_compare = true;
    }

    bool recover_bond_lost = false;
    if(app->bond_lost_fallback ||
       ((app->peer_record.flags & WIIM_PEER_FLAG_BOND_LOST_FALLBACK) != 0U)) {
        app->bond_lost_fallback = false;
        app->peer_record.flags = WIIM_PEER_FLAG_TIMEOUT_EXIT;
        recover_bond_lost = true;
        FURI_LOG_I(TAG, "Link authenticated after bond loss; restoring silent timeout-exit mode");
    }

    bool addr_changed = false;
    if(app->pending_peer_valid) {
        addr_changed =
            (app->peer_record.has_addr == 0U) ||
            (app->peer_record.addr_type != app->pending_peer_addr_type) ||
            (memcmp(app->peer_record.addr, app->pending_peer_addr, sizeof(app->peer_record.addr)) !=
             0);
        if(addr_changed) {
            app->peer_record.addr_type = app->pending_peer_addr_type;
            memcpy(app->peer_record.addr, app->pending_peer_addr, sizeof(app->peer_record.addr));
            app->peer_record.has_addr = 1U;
        }
    }

    if(addr_changed || recover_bond_lost || !app->peer_record_persisted_v2) {
        if(wiim_save_peer_record(app) && addr_changed) {
            FURI_LOG_I(
                TAG,
                "Saved peer BD_ADDR (type=%u, %02X:%02X:%02X:%02X:%02X:%02X)",
                (unsigned)app->peer_record.addr_type,
                app->peer_record.addr[5],
                app->peer_record.addr[4],
                app->peer_record.addr[3],
                app->peer_record.addr[2],
                app->peer_record.addr[1],
                app->peer_record.addr[0]);
        }
    }

    if(recover_bond_lost) {
        wiim_refresh_cccd_state(app);
        app->is_bonded = true;
    }
    if(recover_bond_lost || recover_numeric_compare || addr_changed) {
        // Applies to future connections; leaves current_link_gap_suppressed untouched
        // so this recovery/new-host session still performs one clean 0x13 CCCD flush.
        wiim_sync_timeout_exit_mode(app);
    }
}

static void wiim_adv_timer_stop(WiimRemoteApp* app) {
    __atomic_add_fetch(&app->adv_timer_gen, 1U, __ATOMIC_SEQ_CST);
    if(app->adv_refresh_timer) {
        furi_timer_stop(app->adv_refresh_timer);
    }
}

static void wiim_adv_timer_restart(WiimRemoteApp* app) {
    __atomic_add_fetch(&app->adv_timer_gen, 1U, __ATOMIC_SEQ_CST);
    if(app->adv_refresh_timer) {
        furi_timer_stop(app->adv_refresh_timer);
        furi_timer_start(app->adv_refresh_timer, furi_ms_to_ticks(WIIM_ADV_REFRESH_MS));
    }
}

static void wiim_extra_beacon_snapshot(WiimRemoteApp* app) {
    if(!furi_hal_bt_is_alive()) {
        return;
    }

    app->saved_beacon.was_active = furi_hal_bt_extra_beacon_is_active();
    const GapExtraBeaconConfig* prev_cfg = furi_hal_bt_extra_beacon_get_config();
    if(prev_cfg) {
        memcpy(&app->saved_beacon.config, prev_cfg, sizeof(GapExtraBeaconConfig));
        app->saved_beacon.has_config = true;
    } else {
        app->saved_beacon.has_config = false;
    }

    uint8_t prev_len = furi_hal_bt_extra_beacon_get_data(app->saved_beacon.data);
    if(prev_len > EXTRA_BEACON_MAX_DATA_SIZE) {
        prev_len = EXTRA_BEACON_MAX_DATA_SIZE;
    }
    app->saved_beacon.data_len = prev_len;
    app->saved_beacon.captured = true;

    // Stop any pre-existing user beacon before bt_profile_start() triggers furi_hal_bt_reinit()
    // so Core2 shuts down cleanly and statusbar beacon state stays synchronized.
    if(app->saved_beacon.was_active) {
        if(!furi_hal_bt_extra_beacon_stop()) {
            FURI_LOG_W(TAG, "Failed to stop pre-existing extra beacon during startup");
            app->extra_beacon_mutex_poisoned = true;
        }
    }
}

static void wiim_extra_beacon_stop(WiimRemoteApp* app) {
    if(!app->extra_beacon_ours_active) {
        return;
    }
    if(app->extra_beacon_mutex_poisoned || !furi_hal_bt_is_alive()) {
        app->extra_beacon_ours_active = false;
        return;
    }

    if(furi_hal_bt_extra_beacon_is_active()) {
        if(!furi_hal_bt_extra_beacon_stop()) {
            FURI_LOG_W(TAG, "Failed to stop Stage-1 discovery beacon");
            // Official 1.5.1 gap_extra_beacon_stop() leaks state_mutex on HCI error;
            // avoid subsequent extra-beacon calls that would block on FuriWaitForever.
            app->extra_beacon_mutex_poisoned = true;
        } else {
            FURI_LOG_I(TAG, "Stage-1 discovery beacon stopped");
        }
    }
    app->extra_beacon_ours_active = false;
}

static void wiim_extra_beacon_start(WiimRemoteApp* app) {
    if(app->extra_beacon_ours_active || app->extra_beacon_ours_disabled ||
       app->extra_beacon_mutex_poisoned) {
        return;
    }
    if(!furi_hal_bt_is_alive() || !wiim_profile_is_alive(app)) {
        return;
    }

    // gap_extra_beacon_set_config() returns false unless state == GapExtraBeaconStateStopped
    if(furi_hal_bt_extra_beacon_is_active()) {
        if(!furi_hal_bt_extra_beacon_stop()) {
            FURI_LOG_W(TAG, "Could not stop active extra beacon before reconfiguring");
            app->extra_beacon_mutex_poisoned = true;
            return;
        }
    }

    GapExtraBeaconConfig cfg = {
        .min_adv_interval_ms = WIIM_EXTRA_BEACON_MIN_MS,
        .max_adv_interval_ms = WIIM_EXTRA_BEACON_MAX_MS,
        .adv_channel_map = GapAdvChannelMapAll,
        .adv_power_level = GapAdvPowerLevel_0dBm,
        .address_type = GapAddressTypePublic,
    };
    wiim_ble_profile_get_beacon_mac(cfg.address);

    if(!furi_hal_bt_extra_beacon_set_config(&cfg)) {
        FURI_LOG_W(
            TAG,
            "Extra beacon public-address set_config rejected; disabling extra beacon and continuing with primary ADV only");
        app->extra_beacon_ours_disabled = true;
        return;
    }

    if(!furi_hal_bt_extra_beacon_set_data(
           wiim_stage1_beacon_data, sizeof(wiim_stage1_beacon_data))) {
        FURI_LOG_W(TAG, "Extra beacon set_data failed; continuing with primary ADV only");
        app->extra_beacon_mutex_poisoned = true;
        return;
    }

    if(!furi_hal_bt_extra_beacon_start()) {
        FURI_LOG_W(TAG, "Extra beacon start failed; continuing with primary ADV only");
        app->extra_beacon_mutex_poisoned = true;
        return;
    }

    app->extra_beacon_ours_active = true;
    FURI_LOG_I(
        TAG,
        "Stage-1 discovery beacon started (%s, %u B, addr_type=%u, 0 dBm)",
        WIIM_BLE_ADV_NAME,
        (unsigned)sizeof(wiim_stage1_beacon_data),
        (unsigned)cfg.address_type);
}

static void wiim_extra_beacon_restore_saved(WiimRemoteApp* app) {
    if(!app->saved_beacon.captured || app->extra_beacon_mutex_poisoned ||
       !furi_hal_bt_is_alive()) {
        return;
    }

    if(furi_hal_bt_extra_beacon_is_active()) {
        if(!furi_hal_bt_extra_beacon_stop()) {
            FURI_LOG_W(TAG, "Failed to stop extra beacon during exit restore");
            app->extra_beacon_mutex_poisoned = true;
            return;
        }
    }

    if(app->saved_beacon.has_config) {
        if(!furi_hal_bt_extra_beacon_set_config(&app->saved_beacon.config)) {
            FURI_LOG_W(TAG, "Failed to restore prior extra beacon config");
            return;
        }
    }

    if(!furi_hal_bt_extra_beacon_set_data(app->saved_beacon.data, app->saved_beacon.data_len)) {
        FURI_LOG_W(TAG, "Failed to restore prior extra beacon data");
        app->extra_beacon_mutex_poisoned = true;
        return;
    }

    if(app->saved_beacon.was_active && app->saved_beacon.has_config) {
        if(!furi_hal_bt_extra_beacon_start()) {
            FURI_LOG_W(TAG, "Failed to restart prior user extra beacon");
            app->extra_beacon_mutex_poisoned = true;
        } else {
            FURI_LOG_I(TAG, "Restored prior user extra beacon");
        }
    }
}

static void wiim_noop_key_storage_cb(uint8_t* change_addr_start, uint16_t size, void* context) {
    UNUSED(change_addr_start);
    UNUSED(size);
    UNUSED(context);
}

static void wiim_bt_status_callback(BtStatus status, void* context) {
    furi_assert(context);
    WiimRemoteApp* app = (WiimRemoteApp*)context;
    WiimEvent ev = {
        .type = WiimEventTypeBtStatus,
        .data.bt_status = status,
    };
    furi_message_queue_put(app->event_queue, &ev, 0);
}

static void wiim_ble_link_event_callback(const WiimBleLinkEvent* event, void* context) {
    furi_assert(context);
    furi_assert(event);
    WiimRemoteApp* app = (WiimRemoteApp*)context;

    if(event->type == WiimBleLinkEventConnected && event->status == 0) {
        __atomic_store_n(&app->hci_link_active, true, __ATOMIC_SEQ_CST);
        // Immediately invalidate and stop the 48 s ADV refresh timer so no queued
        // refresh event can race a newly accepted connection.
        wiim_adv_timer_stop(app);
    } else if(event->type == WiimBleLinkEventDisconnected && event->status == 0) {
        __atomic_store_n(&app->hci_link_active, false, __ATOMIC_SEQ_CST);
    } else if(event->type == WiimBleLinkEventProfileStopped) {
        __atomic_store_n(&app->hci_link_active, false, __ATOMIC_SEQ_CST);
        wiim_adv_timer_stop(app);
    }

    WiimEvent ev = {
        .type = WiimEventTypeBleLink,
        .gen = __atomic_load_n(&app->profile_gen, __ATOMIC_SEQ_CST),
        .data.ble_link = *event,
    };
    furi_message_queue_put(app->event_queue, &ev, 0);
}

static void wiim_hold_timer_callback(void* context) {
    furi_assert(context);
    WiimRemoteApp* app = (WiimRemoteApp*)context;
    WiimEvent ev = {
        .type = WiimEventTypeHoldTimeout,
        .gen = __atomic_load_n(&app->hold_timer_gen, __ATOMIC_SEQ_CST),
    };
    furi_message_queue_put(app->event_queue, &ev, 0);
}

static void wiim_adv_refresh_timer_callback(void* context) {
    furi_assert(context);
    WiimRemoteApp* app = (WiimRemoteApp*)context;
    if(wiim_hci_link_active(app)) {
        return;
    }
    WiimEvent ev = {
        .type = WiimEventTypeAdvRefresh,
        .gen = __atomic_load_n(&app->adv_timer_gen, __ATOMIC_SEQ_CST),
    };
    furi_message_queue_put(app->event_queue, &ev, 0);
}

static void wiim_replay_timer_callback(void* context) {
    furi_assert(context);
    WiimRemoteApp* app = (WiimRemoteApp*)context;
    WiimEvent ev = {
        .type = WiimEventTypeReplayPending,
        .gen = __atomic_load_n(&app->replay_timer_gen, __ATOMIC_SEQ_CST),
    };
    furi_message_queue_put(app->event_queue, &ev, 0);
}

static void wiim_tap_release_timer_callback(void* context) {
    furi_assert(context);
    WiimRemoteApp* app = (WiimRemoteApp*)context;
    WiimEvent ev = {
        .type = WiimEventTypeTapRelease,
        .gen = __atomic_load_n(&app->tap_timer_gen, __ATOMIC_SEQ_CST),
    };
    furi_message_queue_put(app->event_queue, &ev, 0);
}

static void wiim_power_pubsub_callback(const void* message, void* context) {
    UNUSED(message);
    furi_assert(context);
    WiimRemoteApp* app = (WiimRemoteApp*)context;
    const bool was_dirty = __atomic_exchange_n(&app->power_dirty, true, __ATOMIC_ACQ_REL);
    if(!was_dirty && app->event_queue &&
       furi_message_queue_get_space(app->event_queue) > WIIM_QUEUE_RESERVE_CRITICAL) {
        WiimEvent ev = {
            .type = WiimEventTypePowerChanged,
        };
        furi_message_queue_put(app->event_queue, &ev, 0);
    }
}

static uint8_t wiim_sample_battery_adc(void) {
    const float voltage_v = furi_hal_power_get_battery_voltage(FuriHalPowerICFuelGauge);
    return wiim_proto_battery_adc_from_volts(voltage_v);
}

static WiimPowerTelemetry wiim_sample_power_telemetry(void) {
    uint8_t pct = furi_hal_power_get_pct();
    if(pct > 100U) {
        pct = 100U;
    }
    WiimPowerTelemetry telemetry = {
        .battery_pct = pct,
        .power_status = wiim_ble_sample_power_status(),
        .battery_adc = wiim_sample_battery_adc(),
    };
    return telemetry;
}

static void
    wiim_send_vendor_power_telemetry(WiimRemoteApp* app, const WiimPowerTelemetry* telemetry) {
    if(!wiim_profile_is_alive(app)) {
        return;
    }
    wiim_ble_send_vendor_power_status(
        app->ble_profile, telemetry->battery_pct, telemetry->power_status, telemetry->battery_adc);
    app->vendor_last_tx_pct = telemetry->battery_pct;
    app->vendor_last_tx_power_status = telemetry->power_status;
    app->vendor_telemetry_tx_valid = true;
}

static void wiim_poll_power_telemetry(WiimRemoteApp* app, bool force_sample) {
    const uint32_t now = furi_get_tick();
    const bool dirty = __atomic_exchange_n(&app->power_dirty, false, __ATOMIC_ACQ_REL);
    if(!force_sample && !dirty && app->battery_sampled &&
       !wiim_state_tick_elapsed(
           now, app->last_battery_tick, furi_ms_to_ticks(WIIM_BATTERY_POLL_MS))) {
        return;
    }

    const WiimPowerTelemetry telemetry = wiim_sample_power_telemetry();
    app->battery_pct = telemetry.battery_pct;
    app->power_status = telemetry.power_status;
    app->battery_adc = telemetry.battery_adc;
    app->last_battery_tick = now;
    app->battery_sampled = true;

    if(app->connected && !app->exiting && !app->resetting_ble && wiim_profile_is_alive(app) &&
       wiim_ble_is_vendor_fcc1_subscribed(app->ble_profile)) {
        const bool changed = wiim_proto_should_push_telemetry(
            app->vendor_telemetry_tx_valid,
            app->vendor_last_tx_pct,
            app->vendor_last_tx_power_status,
            telemetry.battery_pct,
            telemetry.power_status);
        if(changed) {
            wiim_send_vendor_power_telemetry(app, &telemetry);
            FURI_LOG_I(
                TAG,
                "Unsolicited vendor power telemetry pushed (bat=%u%%, pwr=0x%02X, adc=%u)",
                (unsigned)telemetry.battery_pct,
                (unsigned)telemetry.power_status,
                (unsigned)telemetry.battery_adc);
        }
    }
}

static void wiim_pending_clear(WiimRemoteApp* app) {
    __atomic_add_fetch(&app->replay_timer_gen, 1U, __ATOMIC_SEQ_CST);
    if(app->replay_timer) {
        furi_timer_stop(app->replay_timer);
    }
    memset(&app->pending_action, 0, sizeof(app->pending_action));
}

static uint32_t wiim_get_loop_timeout_ticks(const WiimRemoteApp* app) {
    const bool fast_tick = app->ok_hold_active || app->lr_hold_active || app->back_hold_active ||
                           (app->active_hold != WiimHoldNone) ||
                           (app->pending_tap_release != WiimTapReleaseNone) || app->vol_up_held ||
                           app->vol_down_held || app->led_holdoff_active ||
                           app->pending_repair_local_wipe;
    return furi_ms_to_ticks(fast_tick ? WIIM_LOOP_ACTIVE_MS : WIIM_LOOP_IDLE_MS);
}

static void wiim_sync_ui(WiimRemoteApp* app, bool force) {
    const uint32_t now = furi_get_tick();
    WiimUiModel next;
    memset(&next, 0, sizeof(next));

    // Sample Flipper battery/charger telemetry on first sync, power pubsub event,
    // and every ~2000 ms thereafter, pushing live unsolicited updates when connected
    wiim_poll_power_telemetry(app, false);

    next.page = app->page;
    next.battery_pct = app->battery_pct;
    next.power_status = app->power_status;

    switch(app->header_state) {
    case WiimHeaderConnected:
        next.link_state = WiimUiLinkConnected;
        break;
    case WiimHeaderStandby:
        next.link_state = WiimUiLinkStandby;
        break;
    case WiimHeaderSleeping:
        next.link_state = WiimUiLinkSleeping;
        break;
    case WiimHeaderLinking:
        next.link_state = WiimUiLinkLinking;
        break;
    case WiimHeaderAdvertising:
        next.link_state =
            (!app->is_bonded || app->bond_lost_fallback || app->rebind_beacon_active) ?
                WiimUiLinkPairingAdv :
                WiimUiLinkReconnectAdv;
        break;
    case WiimHeaderOff:
        next.link_state = WiimUiLinkOff;
        break;
    case WiimHeaderUnavailable:
    default:
        next.link_state = WiimUiLinkUnavailable;
        break;
    }

    // Steady link pill (filled strictly while encrypted link is active) and steady status text
    next.bt_pill_filled = app->connected;

    // Directional press highlights strictly while physically held (zero post-release tap flash)
    next.active_dirs = app->held_dirs_mask;

    // Progressive OK hold radial fill: 1..10 over 120..1000 ms on Media and Presets views
    if(app->ok_hold_active && !app->ok_hold_fired &&
       (app->page == WiimUiPageMedia || app->page == WiimUiPagePresets)) {
        next.ok_hold_radius = wiim_state_calc_hold_radius(
            now,
            app->ok_hold_start_tick,
            furi_ms_to_ticks(WIIM_OK_RADIAL_START_MS),
            furi_ms_to_ticks(WIIM_HOLD_DURATION_MS),
            10U);
    }

    // Progressive Left/Right hold radial fill: 1..8 over 120..1000 ms on Media view
    // (holds at 8U with alt_glyph after firing until InputTypeRelease)
    if(app->page == WiimUiPageMedia && app->lr_hold_active) {
        const uint8_t lr_r = app->lr_hold_fired ? 8U :
                                                  wiim_state_calc_hold_radius(
                                                      now,
                                                      app->lr_hold_start_tick,
                                                      furi_ms_to_ticks(WIIM_OK_RADIAL_START_MS),
                                                      furi_ms_to_ticks(WIIM_HOLD_DURATION_MS),
                                                      8U);
        if(app->lr_hold_key == InputKeyLeft) {
            next.left_hold_radius = lr_r;
        } else if(app->lr_hold_key == InputKeyRight) {
            next.right_hold_radius = lr_r;
        }
    }

    // Subtle 2 px bottom exit progress bar during awake Back hold (200..1000 ms; 0 while asleep)
    if(app->back_hold_active && app->sleep_state == WiimSleepNone) {
        next.back_hold_pct = wiim_state_calc_hold_radius(
            now,
            app->back_hold_start_tick,
            furi_ms_to_ticks(WIIM_BACK_BAR_START_MS),
            furi_ms_to_ticks(WIIM_HOLD_DURATION_MS),
            100U);
    }

    // Mute / Source alternate glyph shown while Media L/R 1000 ms hold remains pressed
    next.alt_glyph = (app->page == WiimUiPageMedia) ? app->alt_glyph : WiimUiAltNone;

    // Expire buffered first-press action once its 12s TTL elapses
    if(app->pending_action.kind != WiimPendingNone &&
       wiim_state_pending_expired(
           now, app->pending_action.queued_tick, furi_ms_to_ticks(WIIM_PENDING_TTL_MS))) {
        wiim_pending_clear(app);
    }

    if(app->action_toast_active && wiim_state_toast_expired(now, app->action_toast_until_tick)) {
        app->action_toast_active = false;
    }

    if(app->action_toast_active && app->last_action[0] != '\0') {
        next.action_queued = false;
        next.toast_active = true;
        snprintf(next.action_text, sizeof(next.action_text), "%s", app->last_action);
    } else if(app->pending_action.kind != WiimPendingNone) {
        next.action_queued = true;
        next.toast_active = false;
        snprintf(
            next.action_text,
            sizeof(next.action_text),
            "%s",
            app->pending_action.label ? app->pending_action.label : "");
    }

    // Presets page state
    next.preset_bank_high = app->preset_bank_high;
    next.last_preset = app->last_preset;

    // System & Setup page state
    next.sys_cursor = app->sys_cursor;
    next.is_bonded = app->is_bonded;
    next.auto_sleep_preset = (uint8_t)app->auto_sleep_preset;

    // Modal priority: Resetting > ConfirmUnpair > HoldProgress > None
    if(app->resetting_ble) {
        next.modal = WiimUiModalResetting;
    } else if(app->confirm_unpair_open) {
        next.modal = WiimUiModalConfirmUnpair;
    } else if(app->active_hold == WiimHoldBtPair) {
        next.modal = WiimUiModalHoldProgress;
        next.hold_progress_pct = wiim_state_calc_linear_pct(
            now, app->hold_start_tick, furi_ms_to_ticks(app->hold_duration_ms));
    } else {
        next.modal = WiimUiModalNone;
    }

    // Diff-gate: skip mutex acquisition and canvas redraw when snapshot bytes are identical
    if(!force && app->ui_shown_valid && memcmp(&next, &app->ui_shown, sizeof(next)) == 0) {
        return;
    }

    furi_mutex_acquire(app->ui_mutex, FuriWaitForever);
    memcpy(&app->ui_model, &next, sizeof(next));
    furi_mutex_release(app->ui_mutex);

    memcpy(&app->ui_shown, &next, sizeof(next));
    app->ui_shown_valid = true;

    if(app->view_port_attached) {
        view_port_update(app->view_port);
    }
}

static bool wiim_flush_pending_tap(WiimRemoteApp* app, bool send_ble_release) {
    const WiimTapReleaseKind kind = app->pending_tap_release;
    if(kind == WiimTapReleaseNone) {
        return false;
    }
    __atomic_add_fetch(&app->tap_timer_gen, 1U, __ATOMIC_SEQ_CST);
    if(app->tap_release_timer) {
        furi_timer_stop(app->tap_release_timer);
    }
    app->pending_tap_release = WiimTapReleaseNone;
    app->tap_press_tick = 0U;

    if(send_ble_release && app->connected && wiim_profile_is_alive(app)) {
        if(kind == WiimTapReleaseConsumer) {
            wiim_ble_send_consumer(app->ble_profile, WIIM_CONSUMER_RELEASE);
            return true;
        } else if(kind == WiimTapReleaseKeyboard) {
            wiim_ble_send_keyboard(app->ble_profile, WIIM_KB_RELEASE);
            return true;
        }
    }
    return false;
}

static void wiim_arm_tap_release(WiimRemoteApp* app, WiimTapReleaseKind kind) {
    __atomic_add_fetch(&app->tap_timer_gen, 1U, __ATOMIC_SEQ_CST);
    app->pending_tap_release = kind;
    app->tap_press_tick = furi_get_tick();
    if(app->tap_release_timer) {
        furi_timer_stop(app->tap_release_timer);
        furi_timer_start(app->tap_release_timer, furi_ms_to_ticks(WIIM_TAP_HOLD_MS));
    }
}

static bool wiim_release_active_holds(WiimRemoteApp* app, bool send_ble_release) {
    const bool had_consumer = app->vol_up_held || app->vol_down_held ||
                              (app->active_hold == WiimHoldBtPair);

    if(app->active_hold != WiimHoldNone) {
        __atomic_add_fetch(&app->hold_timer_gen, 1U, __ATOMIC_SEQ_CST);
        furi_timer_stop(app->hold_timer);
        app->active_hold = WiimHoldNone;
        app->hold_start_tick = 0U;
        app->hold_duration_ms = 0U;
    }
    app->vol_up_held = false;
    app->vol_down_held = false;
    app->vol_hold_start_tick = 0U;

    bool sent = false;
    if(send_ble_release && app->connected && wiim_profile_is_alive(app)) {
        if(had_consumer) {
            wiim_ble_send_consumer(app->ble_profile, WIIM_CONSUMER_RELEASE);
            sent = true;
        }
    }
    return sent;
}

static void wiim_stop_active_hold(WiimRemoteApp* app) {
    wiim_release_active_holds(app, true);
}

static void wiim_sync_connection_state(WiimRemoteApp* app) {
    // Treat an encrypted active ACL link as ready for HID reports even when a
    // bonded central re-encrypts via LTK without emitting ACI_GAP_PAIRING_COMPLETE.
    const bool was_connected = app->connected;
    const bool now_connected =
        wiim_state_is_link_ready(app->link_active, app->link_encrypted, app->bt_connected);
    if(now_connected != was_connected) {
        app->connected = now_connected;
        if(!was_connected && now_connected) {
            app->action_toast_active = false;
            if(app->sleep_state == WiimSleepNone) {
                app->led_connect_confirm_active = true;
                app->led_connect_confirm_until_tick =
                    furi_get_tick() + furi_ms_to_ticks(WIIM_LED_CONNECT_CONFIRM_MS);
            } else {
                app->led_connect_confirm_active = false;
            }
            if(app->pending_action.kind != WiimPendingNone) {
                if(!wiim_state_pending_expired(
                       furi_get_tick(),
                       app->pending_action.queued_tick,
                       furi_ms_to_ticks(WIIM_PENDING_TTL_MS)) &&
                   app->replay_timer) {
                    const uint32_t replay_delay_ms =
                        wiim_state_replay_delay_ms(app->has_persisted_cccds);
                    __atomic_add_fetch(&app->replay_timer_gen, 1U, __ATOMIC_SEQ_CST);
                    furi_timer_stop(app->replay_timer);
                    furi_timer_start(app->replay_timer, furi_ms_to_ticks(replay_delay_ms));
                } else {
                    wiim_pending_clear(app);
                }
            }
        } else {
            const bool had_timed_hold = (app->active_hold != WiimHoldNone);
            app->led_connect_confirm_active = false;
            __atomic_add_fetch(&app->replay_timer_gen, 1U, __ATOMIC_SEQ_CST);
            if(app->replay_timer) {
                furi_timer_stop(app->replay_timer);
            }
            wiim_flush_pending_tap(app, false);
            wiim_release_active_holds(app, false);
            app->vendor_telemetry_tx_valid = false;
            if(had_timed_hold && app->running && !app->resetting_ble && !app->exiting) {
                wiim_set_last_action(app, "Disconnected");
                wiim_led_flash(app, WiimLedFlashError);
            }
        }
    }

    if(app->connected) {
        app->header_state = (app->sleep_state == WiimSleepConnectedStandby) ? WiimHeaderStandby :
                                                                              WiimHeaderConnected;
    } else if(app->sleep_state == WiimSleepDarkReconnect) {
        app->header_state = WiimHeaderStandby;
    } else if(app->link_active) {
        app->header_state = WiimHeaderLinking;
    } else if(app->sleep_state == WiimSleepDisconnectedRadioOff) {
        app->header_state = WiimHeaderSleeping;
    } else if(app->bt_status == BtStatusUnavailable) {
        app->header_state = WiimHeaderUnavailable;
    } else if(app->bt_status == BtStatusAdvertising) {
        app->header_state = WiimHeaderAdvertising;
    } else {
        app->header_state = WiimHeaderOff;
    }

    const bool should_keepalive = wiim_state_should_keepalive_beacon(
        app->running,
        wiim_profile_is_alive(app),
        app->connected,
        app->link_active,
        wiim_hci_link_active(app),
        app->bt_status == BtStatusAdvertising,
        app->primary_adv_live,
        app->sleep_state);
    const WiimBeaconPolicy beacon_policy = wiim_state_eval_beacon_policy(
        should_keepalive, app->is_bonded, app->bond_lost_fallback, app->rebind_beacon_active);
    switch(beacon_policy) {
    case WiimBeaconPolicyImmediate:
        if(!furi_timer_is_running(app->adv_refresh_timer)) {
            wiim_adv_timer_restart(app);
        }
        app->adv_grace_tracking = false;
        app->rebind_beacon_active = false;
        wiim_extra_beacon_start(app);
        break;
    case WiimBeaconPolicyGraceWait:
        if(!furi_timer_is_running(app->adv_refresh_timer)) {
            wiim_adv_timer_restart(app);
        }
        if(!app->adv_grace_tracking) {
            app->adv_grace_tracking = true;
            app->adv_start_tick = furi_get_tick();
            app->rebind_beacon_active = false;
        }
        wiim_extra_beacon_stop(app);
        break;
    case WiimBeaconPolicyGraceActive:
        if(!furi_timer_is_running(app->adv_refresh_timer)) {
            wiim_adv_timer_restart(app);
        }
        if(!app->adv_grace_tracking) {
            app->adv_grace_tracking = true;
            app->adv_start_tick = furi_get_tick();
        }
        wiim_extra_beacon_start(app);
        break;
    case WiimBeaconPolicyStop:
    default:
        app->adv_grace_tracking = false;
        app->rebind_beacon_active = false;
        if(furi_timer_is_running(app->adv_refresh_timer)) {
            wiim_adv_timer_stop(app);
        }
        wiim_extra_beacon_stop(app);
        break;
    }

    wiim_sync_ui(app, false);
    wiim_sync_led(app);
}

static void wiim_enter_connected_standby(WiimRemoteApp* app) {
    if(app->sleep_state == WiimSleepConnectedStandby || !app->connected) {
        return;
    }
    FURI_LOG_I(TAG, "Entering connected standby (ACL link kept alive)");
    wiim_clear_ui_press_state(app);
    app->led_connect_confirm_active = false;
    app->sleep_state = WiimSleepConnectedStandby;
    app->backlight_off_by_sleep = true;
    notification_message(app->notifications, &sequence_display_backlight_off);
    wiim_sync_connection_state(app);
}

static void wiim_enter_disconnected_radio_sleep(WiimRemoteApp* app) {
    // Note: an asynchronous peer CONNECT_IND racing furi_hal_bt_stop_advertising()
    // is an inherent BLE radio-sleep TOCTOU; any arriving link event exits sleep cleanly.
    if(app->sleep_state == WiimSleepDisconnectedRadioOff || app->connected || app->link_active ||
       wiim_hci_link_active(app)) {
        return;
    }
    FURI_LOG_I(TAG, "Entering disconnected radio sleep");
    wiim_clear_ui_press_state(app);
    app->led_connect_confirm_active = false;
    app->sleep_state = WiimSleepDisconnectedRadioOff;
    app->adv_grace_tracking = false;
    app->rebind_beacon_active = false;
    app->primary_adv_live = false;
    app->primary_adv_wait_active = false;
    app->primary_adv_wait_start_tick = 0U;
    wiim_adv_timer_stop(app);
    wiim_pending_clear(app);
    wiim_extra_beacon_stop(app);
    if(furi_hal_bt_is_alive() && wiim_profile_is_alive(app)) {
        furi_hal_bt_stop_advertising();
        app->bt_status = BtStatusOff;
    } else {
        app->bt_status = BtStatusUnavailable;
    }
    app->backlight_off_by_sleep = true;
    notification_message(app->notifications, &sequence_display_backlight_off);
    wiim_sync_connection_state(app);
}

static void wiim_wake_from_connected_standby(WiimRemoteApp* app) {
    if(app->sleep_state != WiimSleepConnectedStandby) {
        return;
    }
    FURI_LOG_I(TAG, "Waking from connected standby");
    app->sleep_state = WiimSleepNone;
    app->last_activity_tick = furi_get_tick();
    wiim_restore_sleep_backlight(app);
    wiim_sync_connection_state(app);
}

static void wiim_wake_from_disconnected_sleep(WiimRemoteApp* app) {
    if(app->sleep_state != WiimSleepDisconnectedRadioOff) {
        return;
    }
    FURI_LOG_I(TAG, "Waking from disconnected radio sleep");
    app->sleep_state = WiimSleepNone;
    app->adv_grace_tracking = false;
    app->rebind_beacon_active = false;
    app->primary_adv_live = false;
    app->primary_adv_wait_active = false;
    app->primary_adv_wait_start_tick = 0U;
    app->last_activity_tick = furi_get_tick();
    wiim_restore_sleep_backlight(app);

    if(furi_hal_bt_is_alive() && wiim_profile_is_alive(app)) {
        furi_hal_bt_start_advertising();
        app->bt_status = furi_hal_bt_is_active() ? BtStatusAdvertising : BtStatusOff;
    } else {
        app->bt_status = BtStatusUnavailable;
    }
    wiim_sync_connection_state(app);
}

static void wiim_wake_from_dark_reconnect(WiimRemoteApp* app) {
    if(app->sleep_state != WiimSleepDarkReconnect) {
        return;
    }
    FURI_LOG_I(TAG, "Waking from dark reconnect sleep");
    app->sleep_state = WiimSleepNone;
    app->last_activity_tick = furi_get_tick();
    wiim_restore_sleep_backlight(app);

    if(app->bt_status != BtStatusAdvertising) {
        app->primary_adv_live = false;
        app->primary_adv_wait_active = false;
        app->primary_adv_wait_start_tick = 0U;
    }
    if(!app->connected && !app->link_active && !wiim_hci_link_active(app) &&
       app->bt_status != BtStatusAdvertising && furi_hal_bt_is_alive() &&
       wiim_profile_is_alive(app)) {
        app->primary_adv_live = false;
        app->primary_adv_wait_active = false;
        app->primary_adv_wait_start_tick = 0U;
        furi_hal_bt_start_advertising();
        app->bt_status = furi_hal_bt_is_active() ? BtStatusAdvertising : BtStatusOff;
    }
    wiim_sync_connection_state(app);
}

static void wiim_apply_sleep_link_event(WiimRemoteApp* app, WiimSleepLinkEvent ev) {
    const WiimSleepState prev = app->sleep_state;
    const WiimSleepTransition tr = wiim_state_eval_sleep_link_event(prev, ev);
    app->sleep_state = tr.next_state;
    if(tr.restore_backlight) {
        wiim_restore_sleep_backlight(app);
    }
    if(tr.reset_activity_tick) {
        app->last_activity_tick = furi_get_tick();
    }
    if(prev != tr.next_state) {
        FURI_LOG_I(
            TAG,
            "Sleep state transition %u -> %u (event=%u, backlight=%u)",
            (unsigned)prev,
            (unsigned)tr.next_state,
            (unsigned)ev,
            (unsigned)tr.restore_backlight);
    }
}

static void wiim_check_rebind_beacon(WiimRemoteApp* app) {
    if(wiim_state_should_enable_rebind_beacon(
           app->running,
           app->adv_grace_tracking,
           app->rebind_beacon_active,
           app->is_bonded,
           app->bond_lost_fallback,
           app->connected,
           app->link_active,
           wiim_hci_link_active(app),
           app->sleep_state == WiimSleepDisconnectedRadioOff,
           furi_get_tick(),
           app->adv_start_tick,
           furi_ms_to_ticks(WIIM_REBIND_BEACON_DELAY_MS))) {
        app->rebind_beacon_active = true;
        FURI_LOG_I(
            TAG,
            "Bonded reconnect grace window (%u ms) elapsed; enabling Stage-1 discovery beacon",
            (unsigned)WIIM_REBIND_BEACON_DELAY_MS);
        wiim_sync_connection_state(app);
    }
}

static void wiim_check_idle_sleep(WiimRemoteApp* app) {
    const WiimAutoSleepTiming timing = wiim_peer_auto_sleep_timing(app->auto_sleep_preset);
    const uint32_t pair_mode_ms = wiim_state_pair_mode_timeout_ms(app->auto_sleep_preset);
    const WiimIdleSleepInput in = {
        .sleep_state = app->sleep_state,
        .modal_active = app->confirm_unpair_open || app->resetting_ble,
        .hold_or_press_active = app->ok_hold_active || app->lr_hold_active ||
                                app->back_hold_active || app->preset_press_active,
        .connected = app->connected,
        .link_active = app->link_active,
        .hci_link_active = wiim_hci_link_active(app),
        .is_bonded = app->is_bonded,
        .bond_lost_fallback = app->bond_lost_fallback,
        .vol_or_timed_or_tap_active = app->vol_up_held || app->vol_down_held ||
                                      (app->active_hold != WiimHoldNone) ||
                                      (app->pending_tap_release != WiimTapReleaseNone),
        .now_tick = furi_get_tick(),
        .last_activity_tick = app->last_activity_tick,
        .connected_timeout_ticks =
            (timing.connected_ms > 0U) ? furi_ms_to_ticks(timing.connected_ms) : 0U,
        .disconnected_timeout_ticks =
            (timing.disconnected_ms > 0U) ? furi_ms_to_ticks(timing.disconnected_ms) : 0U,
        .pair_mode_timeout_ticks = (pair_mode_ms > 0U) ? furi_ms_to_ticks(pair_mode_ms) : 0U,
    };
    const WiimIdleSleepAction action = wiim_state_eval_idle_sleep(&in);
    if(action == WiimIdleSleepEnterStandby) {
        wiim_enter_connected_standby(app);
    } else if(action == WiimIdleSleepEnterRadioSleep) {
        wiim_enter_disconnected_radio_sleep(app);
    }
}

static void wiim_queue_or_reject_disconnected(
    WiimRemoteApp* app,
    WiimPendingKind kind,
    uint16_t code,
    const char* label,
    uint8_t preset_slot) {
    if(app->is_bonded || app->link_active || wiim_hci_link_active(app)) {
        app->pending_action.kind = kind;
        app->pending_action.code = code;
        app->pending_action.label = label;
        app->pending_action.queued_tick = furi_get_tick();
        app->pending_action.preset_slot = preset_slot;
        if(app->sleep_state == WiimSleepDisconnectedRadioOff) {
            wiim_wake_from_disconnected_sleep(app);
        } else if(app->sleep_state == WiimSleepDarkReconnect) {
            wiim_wake_from_dark_reconnect(app);
        }
        app->action_toast_active = false;
        wiim_sync_ui(app, false);
        wiim_led_flash(app, WiimLedFlashQueued);
    } else {
        wiim_pending_clear(app);
        wiim_set_last_action(app, "Not Paired");
        wiim_sync_ui(app, false);
        wiim_led_flash(app, WiimLedFlashReject);
    }
}

static void wiim_tap_consumer(WiimRemoteApp* app, uint16_t usage, const char* label) {
    if(app->active_hold != WiimHoldNone) {
        wiim_release_active_holds(app, true);
    }
    if(!app->connected || !wiim_profile_is_alive(app)) {
        wiim_flush_pending_tap(app, false);
        wiim_queue_or_reject_disconnected(app, WiimPendingConsumerTap, usage, label, 0U);
        return;
    }

    wiim_flush_pending_tap(app, true);
    wiim_pending_clear(app);
    // Consumer tap overrides the shared Consumer Control report; clear any active volume hold.
    if(app->vol_up_held || app->vol_down_held) {
        app->vol_up_held = false;
        app->vol_down_held = false;
        app->vol_hold_start_tick = 0U;
        app->held_dirs_mask &= (uint8_t) ~(WiimUiDirBitUp | WiimUiDirBitDown);
    }

    wiim_sync_ui(app, false);
    wiim_ble_send_consumer(app->ble_profile, usage);
    wiim_led_flash(app, WiimLedFlashTxTap);
    wiim_arm_tap_release(app, WiimTapReleaseConsumer);
}

static bool wiim_tap_keyboard_ex(
    WiimRemoteApp* app,
    uint8_t keycode,
    const char* label,
    uint8_t preset_slot) {
    if(app->active_hold != WiimHoldNone) {
        wiim_release_active_holds(app, true);
    }
    if(!app->connected || !wiim_profile_is_alive(app)) {
        wiim_flush_pending_tap(app, false);
        wiim_queue_or_reject_disconnected(
            app, WiimPendingKeyboardTap, keycode, label, preset_slot);
        return false;
    }

    wiim_flush_pending_tap(app, true);
    wiim_pending_clear(app);
    if(preset_slot != 0U) {
        app->last_preset = preset_slot;
    }
    wiim_sync_ui(app, false);
    wiim_ble_send_keyboard(app->ble_profile, keycode);
    wiim_led_flash(app, WiimLedFlashTxTap);
    wiim_arm_tap_release(app, WiimTapReleaseKeyboard);
    return true;
}

static bool wiim_tap_keyboard(WiimRemoteApp* app, uint8_t keycode, const char* label) {
    return wiim_tap_keyboard_ex(app, keycode, label, 0U);
}

static void wiim_start_timed_hold(WiimRemoteApp* app, WiimHoldKind kind, uint32_t duration_ms) {
    if(!app->connected || !wiim_profile_is_alive(app)) {
        if(app->sleep_state == WiimSleepDisconnectedRadioOff) {
            wiim_wake_from_disconnected_sleep(app);
        } else if(app->sleep_state == WiimSleepDarkReconnect) {
            wiim_wake_from_dark_reconnect(app);
        }
        wiim_set_last_action(
            app,
            (app->is_bonded || app->link_active || wiim_hci_link_active(app)) ? "Connect First" :
                                                                                "Not Paired");
        wiim_sync_ui(app, false);
        wiim_led_flash(app, WiimLedFlashReject);
        return;
    }

    wiim_release_active_holds(app, true);
    wiim_flush_pending_tap(app, true);
    wiim_pending_clear(app);
    app->led_connect_confirm_active = false;

    if(kind == WiimHoldBtPair) {
        wiim_ble_send_consumer(app->ble_profile, WIIM_CONSUMER_PLAY_PAUSE);
    }

    __atomic_add_fetch(&app->hold_timer_gen, 1U, __ATOMIC_SEQ_CST);
    app->active_hold = kind;
    app->hold_start_tick = furi_get_tick();
    app->hold_duration_ms = duration_ms;
    furi_timer_start(app->hold_timer, furi_ms_to_ticks(duration_ms));
    wiim_sync_ui(app, false);
    wiim_sync_led(app);
}

static void wiim_drain_queued_inputs(WiimRemoteApp* app) {
    WiimEvent preserved[12];
    size_t preserved_count = 0U;
    bool has_power_changed = false;
    WiimEvent ev;
    const uint32_t cur_profile_gen = __atomic_load_n(&app->profile_gen, __ATOMIC_SEQ_CST);
    const uint32_t cur_hold_gen = __atomic_load_n(&app->hold_timer_gen, __ATOMIC_SEQ_CST);
    const uint32_t cur_adv_gen = __atomic_load_n(&app->adv_timer_gen, __ATOMIC_SEQ_CST);
    const uint32_t cur_replay_gen = __atomic_load_n(&app->replay_timer_gen, __ATOMIC_SEQ_CST);
    const uint32_t cur_tap_gen = __atomic_load_n(&app->tap_timer_gen, __ATOMIC_SEQ_CST);
    const size_t cap = sizeof(preserved) / sizeof(preserved[0]);

    while(furi_message_queue_get(app->event_queue, &ev, 0) == FuriStatusOk) {
        if(ev.type == WiimEventTypeInput) {
            continue;
        }
        if((ev.type == WiimEventTypeBleLink && ev.gen != cur_profile_gen) ||
           (ev.type == WiimEventTypeHoldTimeout && ev.gen != cur_hold_gen) ||
           (ev.type == WiimEventTypeAdvRefresh && ev.gen != cur_adv_gen) ||
           (ev.type == WiimEventTypeReplayPending && ev.gen != cur_replay_gen) ||
           (ev.type == WiimEventTypeTapRelease && ev.gen != cur_tap_gen)) {
            continue;
        }
        if(ev.type == WiimEventTypePowerChanged) {
            if(has_power_changed) {
                continue;
            }
            has_power_changed = true;
        }
        if(ev.type == WiimEventTypeBtStatus) {
            // Remove any earlier stale BtStatus while preserving exact chronological
            // ordering relative to BleLink events, then append the newest BtStatus at tail.
            for(size_t i = 0U; i < preserved_count; i++) {
                if(preserved[i].type == WiimEventTypeBtStatus) {
                    if((i + 1U) < preserved_count) {
                        memmove(
                            &preserved[i],
                            &preserved[i + 1U],
                            (preserved_count - i - 1U) * sizeof(preserved[0]));
                    }
                    preserved_count--;
                    break;
                }
            }
            if(preserved_count < cap) {
                preserved[preserved_count++] = ev;
            } else {
                // Guaranteed preservation even if all 12 slots are occupied:
                // evict the oldest non-BleLink slot (or slot 0 if all are BleLink)
                // and append latest BtStatus at the tail.
                size_t evict = 0U;
                for(size_t i = 0U; i < preserved_count; i++) {
                    if(preserved[i].type != WiimEventTypeBleLink) {
                        evict = i;
                        break;
                    }
                }
                if((evict + 1U) < preserved_count) {
                    memmove(
                        &preserved[evict],
                        &preserved[evict + 1U],
                        (preserved_count - evict - 1U) * sizeof(preserved[0]));
                }
                preserved[preserved_count - 1U] = ev;
            }
            continue;
        }
        if(preserved_count < cap) {
            preserved[preserved_count++] = ev;
        }
    }

    for(size_t i = 0U; i < preserved_count; i++) {
        furi_message_queue_put(app->event_queue, &preserved[i], 0);
    }
}

static void wiim_reset_ble_pairing_local(WiimRemoteApp* app, WiimLocalWipeReason reason) {
    const bool is_user_unpair = (reason == WiimLocalWipeUserUnpair);
    const bool prev_resetting = app->resetting_ble;

    if(is_user_unpair) {
        wiim_release_active_holds(app, true);
        wiim_flush_pending_tap(app, true);
        if(app->connected && wiim_profile_is_alive(app) &&
           wiim_ble_is_vendor_fcc1_subscribed(app->ble_profile)) {
            wiim_ble_send_vendor_startpair(app->ble_profile);
            FURI_LOG_I(TAG, "Sent remote unbind notification (startpair) on 0xFCC1");
            for(uint8_t step = 0U;
                step < (WIIM_UNPAIR_NOTIFY_FLUSH_MS / WIIM_UNPAIR_NOTIFY_POLL_MS);
                step++) {
                if(!wiim_hci_link_active(app)) {
                    break;
                }
                furi_delay_ms(WIIM_UNPAIR_NOTIFY_POLL_MS);
            }
        }
    } else {
        wiim_release_active_holds(app, false);
        wiim_flush_pending_tap(app, false);
    }

    wiim_clear_ui_press_state(app);
    wiim_adv_timer_stop(app);
    wiim_pending_clear(app);
    wiim_extra_beacon_stop(app);

    app->confirm_unpair_open = false;
    app->pending_repair_local_wipe = false;
    app->pending_repair_wipe_tick = 0U;
    app->led_connect_confirm_active = false;
    app->last_preset = 0U;

    bool restore_backlight = false;
    app->sleep_state =
        wiim_state_sleep_after_local_wipe(app->sleep_state, reason, &restore_backlight);
    if(restore_backlight || is_user_unpair) {
        wiim_restore_sleep_backlight(app);
    }
    if(app->sleep_state == WiimSleepNone) {
        app->sleep_swallow_key_active = false;
        app->wake_consume_back_short = false;
    }
    app->last_activity_tick = furi_get_tick();

    const WiimAutoSleepPreset saved_auto_sleep = app->auto_sleep_preset;
    const bool saved_bank_high = app->preset_bank_high;
    app->is_bonded = false;
    app->has_persisted_cccds = false;
    app->bond_lost_fallback = false;
    app->numeric_compare_fallback = false;
    app->adv_grace_tracking = false;
    app->rebind_beacon_active = false;
    app->current_link_gap_suppressed = false;
    app->primary_adv_live = false;
    app->primary_adv_wait_active = false;
    app->primary_adv_wait_start_tick = 0U;
    app->pending_peer_valid = false;
    app->pending_peer_addr_type = 0;
    memset(app->pending_peer_addr, 0, sizeof(app->pending_peer_addr));
    wiim_peer_init_defaults(&app->peer_record, saved_auto_sleep, saved_bank_high);
    app->auto_sleep_preset = (WiimAutoSleepPreset)app->peer_record.auto_sleep_preset;
    app->preset_bank_high = saved_bank_high;
    app->peer_record_persisted_v2 = false;
    if(!wiim_save_peer_record(app)) {
        storage_simply_remove(app->storage, APP_DATA_PATH(WIIM_PEER_STORAGE_NAME));
        app->preset_bank_dirty = true;
    }

    app->bt_status = BtStatusOff;
    app->bt_connected = false;
    app->link_active = false;
    app->link_encrypted = false;
    app->conn_handle = 0;
    app->vendor_telemetry_tx_valid = false;
    if(is_user_unpair) {
        app->back_hold_active = false;
    }

    // For HostRepair / SuppressedBondLost, hold resetting_ble strictly across the
    // synchronous ~300 ms restart without force-redrawing the "Unpairing..." modal.
    app->resetting_ble = true;
    if(is_user_unpair) {
        wiim_sync_connection_state(app);
    } else {
        app->connected = false;
        app->header_state = (app->sleep_state == WiimSleepDarkReconnect) ? WiimHeaderStandby :
                                                                           WiimHeaderOff;
        wiim_sync_led(app);
    }

    // 1. Stop advertising / terminate any active link before wiping keys so
    //    bt_keys_storage_delete() never races an active ACL connection.
    bt_disconnect(app->bt);

    // 2. Wipe Core2 security DB and regenerate random erk/irk in .wiim_bt.keys (44 B).
    bt_forget_bonded_devices(app->bt);

    // 3. FIFO barrier on BtSrv's message queue: bt_disconnect() blocks until the
    //    queued bt_keys_storage_delete() completes and flushes .wiim_bt.keys.
    bt_disconnect(app->bt);

    // 4. Quiesce old profile callbacks, advance generation to drop stale link events,
    //    then restart our profile so bt_change_profile() reloads .wiim_bt.keys and
    //    furi_hal_bt_change_app() stops/frees the old instance cleanly, restarts
    //    Core2 (Reset SHCI), and pushes the newly generated erk/irk via gap_init().
    __atomic_add_fetch(&app->profile_gen, 1U, __ATOMIC_SEQ_CST);
    wiim_profile_prepare_stop(app);
    __atomic_store_n(&app->hci_link_active, false, __ATOMIC_SEQ_CST);
    app->ble_profile = bt_profile_start(app->bt, ble_profile_wiim_remote, &app->profile_params);
    if(!app->ble_profile) {
        __atomic_store_n(&app->profile_alive, false, __ATOMIC_RELEASE);
        FURI_LOG_W(
            TAG,
            "Failed to restart WiiM BLE profile after local bond wipe (reason=%u)",
            (unsigned)reason);
        app->bt_status = BtStatusUnavailable;
        app->primary_adv_live = false;
        app->primary_adv_wait_active = false;
        app->primary_adv_wait_start_tick = 0U;
        app->last_activity_tick = furi_get_tick();
        if(!is_user_unpair) {
            app->resetting_ble = prev_resetting;
        }
        if(app->sleep_state == WiimSleepNone) {
            wiim_set_last_action(app, "BT Off");
            wiim_led_flash(app, WiimLedFlashError);
        }
        wiim_sync_connection_state(app);
        return;
    }
    app->ble_profile_ever_started = true;
    wiim_sync_timeout_exit_mode(app);

    // Keep primary_adv_live = false until WiimEventTypeBtStatus(BtStatusAdvertising)
    // confirms Core2 entered GapStateAdvFast (3) before starting the Stage-1 extra beacon.
    app->primary_adv_live = false;
    app->primary_adv_wait_active = false;
    app->primary_adv_wait_start_tick = 0U;
    if(furi_hal_bt_is_alive()) {
        if(!furi_hal_bt_is_active()) {
            furi_hal_bt_start_advertising();
        }
        app->bt_status = furi_hal_bt_is_active() ? BtStatusAdvertising : BtStatusOff;
    } else {
        app->bt_status = BtStatusUnavailable;
    }

    app->last_activity_tick = furi_get_tick();
    if(!is_user_unpair) {
        app->resetting_ble = prev_resetting;
    }

    if(is_user_unpair) {
        wiim_set_last_action(app, "Unpaired");
        wiim_sync_connection_state(app);
        FURI_LOG_I(TAG, "BLE bond reset & profile root-key reload complete (UserUnpair)");
        wiim_led_flash(app, WiimLedFlashUnpair);
        wiim_haptic_tick(app);
    } else {
        if(app->sleep_state == WiimSleepNone) {
            wiim_set_last_action(app, "Pair Lost");
            wiim_led_flash(app, WiimLedFlashError);
        }
        wiim_sync_connection_state(app);
        FURI_LOG_I(
            TAG,
            "BLE local bond wipe & profile restart complete (reason=%u, sleep=%u)",
            (unsigned)reason,
            (unsigned)app->sleep_state);
    }
}

static void wiim_check_pending_repair_wipe(WiimRemoteApp* app) {
    if(wiim_state_should_run_repair_wipe_fallback(
           app->running,
           app->exiting,
           app->pending_repair_local_wipe,
           furi_get_tick(),
           app->pending_repair_wipe_tick,
           furi_ms_to_ticks(WIIM_REPAIR_WIPE_FALLBACK_MS))) {
        FURI_LOG_W(
            TAG,
            "Host Repair disconnect not received within %u ms; running fallback local bond wipe",
            (unsigned)WIIM_REPAIR_WIPE_FALLBACK_MS);
        app->pending_repair_local_wipe = false;
        wiim_reset_ble_pairing_local(app, WiimLocalWipeHostRepair);
    }
}

static void wiim_check_primary_adv_recovery(WiimRemoteApp* app) {
    const uint32_t now = furi_get_tick();
    const bool radio_alive = furi_hal_bt_is_alive();
    const bool radio_active = radio_alive && furi_hal_bt_is_active();
    const bool bt_status_recoverable = (app->bt_status == BtStatusAdvertising) ||
                                       (app->bt_status == BtStatusOff);
    const WiimAdvRecoveryAction action = wiim_state_eval_primary_adv_recovery(
        app->running,
        app->exiting,
        wiim_profile_is_alive(app),
        radio_alive,
        radio_active,
        app->connected,
        app->link_active,
        wiim_hci_link_active(app),
        bt_status_recoverable,
        app->primary_adv_live,
        app->resetting_ble,
        app->sleep_state,
        app->primary_adv_wait_active,
        now,
        app->primary_adv_wait_start_tick,
        furi_ms_to_ticks(WIIM_ADV_LIVE_RECOVERY_MS));

    if(action == WiimAdvRecoveryReset) {
        app->primary_adv_wait_active = false;
        app->primary_adv_wait_start_tick = 0U;
    } else if(action == WiimAdvRecoveryWait) {
        if(!app->primary_adv_wait_active) {
            app->primary_adv_wait_active = true;
            app->primary_adv_wait_start_tick = now;
        }
    } else if(action == WiimAdvRecoveryPromote) {
        app->primary_adv_wait_active = false;
        app->primary_adv_wait_start_tick = 0U;
        app->bt_status = BtStatusAdvertising;
        app->bt_connected = false;
        app->primary_adv_live = true;
        FURI_LOG_W(
            TAG,
            "Recovered primary_adv_live after %u ms of active advertising",
            (unsigned)WIIM_ADV_LIVE_RECOVERY_MS);
        wiim_sync_connection_state(app);
    }
}

static void wiim_render_callback(Canvas* canvas, void* context) {
    furi_assert(context);
    WiimRemoteApp* app = (WiimRemoteApp*)context;
    WiimUiModel snap;
    furi_mutex_acquire(app->ui_mutex, FuriWaitForever);
    memcpy(&snap, &app->ui_model, sizeof(snap));
    furi_mutex_release(app->ui_mutex);
    wiim_ui_render(canvas, &snap);
}

static void wiim_input_callback(InputEvent* input_event, void* context) {
    furi_assert(context);
    furi_assert(input_event);
    FuriMessageQueue* event_queue = (FuriMessageQueue*)context;
    const uint32_t free_space = furi_message_queue_get_space(event_queue);

    // Reserve critical slots strictly for BLE link/status/timer events.
    if(!wiim_state_should_accept_input_queue(
           free_space,
           input_event->type == InputTypeRepeat,
           input_event->type == InputTypeRelease)) {
        return;
    }

    WiimEvent ev = {
        .type = WiimEventTypeInput,
        .data.input = *input_event,
    };
    // Never block GuiSrv if the queue is temporarily full
    furi_message_queue_put(event_queue, &ev, 0);
}

static void wiim_step_auto_sleep(WiimRemoteApp* app, int8_t delta) {
    const WiimAutoSleepPreset next = wiim_peer_step_auto_sleep(app->auto_sleep_preset, delta);
    app->auto_sleep_preset = next;
    app->peer_record.auto_sleep_preset = (uint8_t)next;
    wiim_save_peer_record(app);
}

static void wiim_exit_app_clean(WiimRemoteApp* app) {
    app->back_hold_active = false;
    app->wake_consume_back_short = false;
    app->exiting = true;
    const bool sent_hold_release = wiim_release_active_holds(app, true);
    const bool sent_tap_release = wiim_flush_pending_tap(app, true);
    if(sent_hold_release || sent_tap_release) {
        furi_delay_ms(WIIM_EXIT_RELEASE_FLUSH_MS);
    }
    app->running = false;
}

static void wiim_check_button_holds(WiimRemoteApp* app) {
    if(!app->running) {
        return;
    }
    const uint32_t now = furi_get_tick();
    const uint32_t hold_ticks = furi_ms_to_ticks(WIIM_HOLD_DURATION_MS);

    if(app->back_hold_active &&
       wiim_state_tick_elapsed(now, app->back_hold_start_tick, hold_ticks)) {
        wiim_exit_app_clean(app);
        return;
    }

    // Non-blocking 50 ms tap safety fallback (>= 65 ms) if timer event was delayed/dropped.
    if(app->pending_tap_release != WiimTapReleaseNone &&
       wiim_state_tick_elapsed(now, app->tap_press_tick, furi_ms_to_ticks(WIIM_TAP_FALLBACK_MS))) {
        wiim_flush_pending_tap(app, true);
    }

    // Elapsed-tick fallback expiration (duration + 250 ms) for active timed holds.
    if(app->active_hold != WiimHoldNone) {
        const uint32_t fallback_ms = app->hold_duration_ms + WIIM_HOLD_FALLBACK_PAD_MS;
        if(wiim_state_tick_elapsed(now, app->hold_start_tick, furi_ms_to_ticks(fallback_ms))) {
            FURI_LOG_W(
                TAG, "Timed hold fallback expiration after %lu ms", (unsigned long)fallback_ms);
            const WiimHoldKind completed_hold = app->active_hold;
            wiim_release_active_holds(app, true);
            if(completed_hold == WiimHoldBtPair) {
                wiim_haptic_tick(app);
                wiim_led_flash(app, WiimLedFlashBtPairDone);
            }
            app->last_activity_tick = now;
        }
    }

    // Client-side 7,000 ms volume hold safety watchdog prevents runaway host ramps.
    if((app->vol_up_held || app->vol_down_held) &&
       wiim_state_tick_elapsed(
           now, app->vol_hold_start_tick, furi_ms_to_ticks(WIIM_VOL_HOLD_MAX_MS))) {
        FURI_LOG_W(
            TAG,
            "Volume hold exceeded %u ms safety limit; auto-releasing",
            (unsigned)WIIM_VOL_HOLD_MAX_MS);
        app->vol_up_held = false;
        app->vol_down_held = false;
        app->vol_hold_start_tick = 0U;
        app->held_dirs_mask &= (uint8_t) ~(WiimUiDirBitUp | WiimUiDirBitDown);
        if(app->connected && wiim_profile_is_alive(app)) {
            wiim_ble_send_consumer(app->ble_profile, WIIM_CONSUMER_RELEASE);
        }
        wiim_set_last_action(app, "Hold Limit");
        wiim_led_flash(app, WiimLedFlashError);
    }

    if(app->ok_hold_active && !app->ok_hold_fired &&
       (app->page == WiimUiPageMedia || app->page == WiimUiPagePresets) &&
       wiim_state_tick_elapsed(now, app->ok_hold_start_tick, hold_ticks)) {
        wiim_release_active_holds(app, true);
        wiim_clear_ui_press_state(app);
        app->ok_hold_fired = true;
        app->page = (app->page == WiimUiPageMedia) ? WiimUiPagePresets : WiimUiPageMedia;
        wiim_haptic_tick(app);
        return;
    }

    if(app->page == WiimUiPageMedia && app->lr_hold_active && !app->lr_hold_fired &&
       wiim_state_tick_elapsed(now, app->lr_hold_start_tick, hold_ticks)) {
        app->lr_hold_fired = true;
        if(app->lr_hold_key == InputKeyLeft) {
            app->alt_glyph = WiimUiAltMute;
            wiim_haptic_tick(app);
            wiim_tap_consumer(app, WIIM_CONSUMER_MUTE, "Mute");
        } else if(app->lr_hold_key == InputKeyRight) {
            app->alt_glyph = WiimUiAltSource;
            wiim_haptic_tick(app);
            wiim_tap_keyboard(app, WIIM_KB_SOURCE_SWITCH, "Source");
        }
    }
}

static void wiim_handle_media_page(WiimRemoteApp* app, const InputEvent* ev) {
    // Only Up/Down drive held_dirs_mask on Media view; Left/Right use progressive radial hold
    // (120 ms deadzone -> 1..8 fill) just like OK, avoiding an 8 -> 1 -> 8 visual jump.
    if(ev->key == InputKeyUp || ev->key == InputKeyDown) {
        const uint8_t dir_bit = wiim_dir_bit_for_key(ev->key);
        if(ev->type == InputTypePress) {
            app->held_dirs_mask |= dir_bit;
        } else if(ev->type == InputTypeRelease) {
            app->held_dirs_mask &= (uint8_t)~dir_bit;
        }
    }

    // Volume Up / Down act on key-down and repeat while held on WiiM receivers
    if(ev->key == InputKeyUp) {
        if(ev->type == InputTypePress) {
            if(app->connected && wiim_profile_is_alive(app)) {
                wiim_flush_pending_tap(app, true);
                wiim_pending_clear(app);
                app->led_connect_confirm_active = false;
                app->vol_up_held = true;
                app->vol_hold_start_tick = furi_get_tick();
                wiim_ble_send_consumer(app->ble_profile, WIIM_CONSUMER_VOL_UP);
            } else {
                app->vol_up_held = false;
                if(!app->vol_down_held) {
                    app->vol_hold_start_tick = 0U;
                }
                wiim_queue_or_reject_disconnected(
                    app, WiimPendingConsumerTap, WIIM_CONSUMER_VOL_UP, "Vol +", 0U);
            }
        } else if(ev->type == InputTypeRelease && app->vol_up_held) {
            app->vol_up_held = false;
            if(app->connected && wiim_profile_is_alive(app)) {
                if(app->vol_down_held) {
                    wiim_ble_send_consumer(app->ble_profile, WIIM_CONSUMER_VOL_DOWN);
                } else {
                    app->vol_hold_start_tick = 0U;
                    wiim_ble_send_consumer(app->ble_profile, WIIM_CONSUMER_RELEASE);
                }
            } else if(!app->vol_down_held) {
                app->vol_hold_start_tick = 0U;
            }
        }
    } else if(ev->key == InputKeyDown) {
        if(ev->type == InputTypePress) {
            if(app->connected && wiim_profile_is_alive(app)) {
                wiim_flush_pending_tap(app, true);
                wiim_pending_clear(app);
                app->led_connect_confirm_active = false;
                app->vol_down_held = true;
                app->vol_hold_start_tick = furi_get_tick();
                wiim_ble_send_consumer(app->ble_profile, WIIM_CONSUMER_VOL_DOWN);
            } else {
                app->vol_down_held = false;
                if(!app->vol_up_held) {
                    app->vol_hold_start_tick = 0U;
                }
                wiim_queue_or_reject_disconnected(
                    app, WiimPendingConsumerTap, WIIM_CONSUMER_VOL_DOWN, "Vol -", 0U);
            }
        } else if(ev->type == InputTypeRelease && app->vol_down_held) {
            app->vol_down_held = false;
            if(app->connected && wiim_profile_is_alive(app)) {
                if(app->vol_up_held) {
                    wiim_ble_send_consumer(app->ble_profile, WIIM_CONSUMER_VOL_UP);
                } else {
                    app->vol_hold_start_tick = 0U;
                    wiim_ble_send_consumer(app->ble_profile, WIIM_CONSUMER_RELEASE);
                }
            } else if(!app->vol_up_held) {
                app->vol_hold_start_tick = 0U;
            }
        }
    } else if(ev->key == InputKeyLeft || ev->key == InputKeyRight) {
        // Deliberate 1000 ms hold (Mute / Source) vs release before threshold (Prev / Next)
        if(ev->type == InputTypePress) {
            if(app->lr_hold_active) {
                return;
            }
            app->alt_glyph = WiimUiAltNone;
            app->lr_hold_active = true;
            app->lr_hold_fired = false;
            app->lr_hold_key = ev->key;
            app->lr_hold_start_tick = furi_get_tick();
        } else if(ev->type == InputTypeRelease) {
            if(ev->key == InputKeyLeft && app->alt_glyph == WiimUiAltMute) {
                app->alt_glyph = WiimUiAltNone;
            } else if(ev->key == InputKeyRight && app->alt_glyph == WiimUiAltSource) {
                app->alt_glyph = WiimUiAltNone;
            }
            if(app->lr_hold_active && app->lr_hold_key == ev->key) {
                const bool fired = app->lr_hold_fired;
                app->lr_hold_active = false;
                app->lr_hold_fired = false;
                if(!fired) {
                    if(ev->key == InputKeyLeft) {
                        wiim_tap_consumer(app, WIIM_CONSUMER_PREV_TRACK, "Prev");
                    } else {
                        wiim_tap_consumer(app, WIIM_CONSUMER_NEXT_TRACK, "Next");
                    }
                }
            }
        }
    } else if(ev->key == InputKeyOk) {
        // Deliberate 1000 ms OK hold switches to Presets; pre-threshold release sends Play/Pause
        if(ev->type == InputTypePress) {
            app->ok_hold_active = true;
            app->ok_hold_fired = false;
            app->ok_hold_start_tick = furi_get_tick();
        } else if(ev->type == InputTypeRelease) {
            if(app->ok_hold_active && !app->ok_hold_fired) {
                app->ok_hold_active = false;
                wiim_tap_consumer(app, WIIM_CONSUMER_PLAY_PAUSE, "Play");
            } else {
                app->ok_hold_active = false;
                app->ok_hold_fired = false;
            }
        }
    }
}

static void wiim_handle_presets_page(WiimRemoteApp* app, const InputEvent* ev) {
    const uint8_t dir_bit = wiim_dir_bit_for_key(ev->key);
    if(dir_bit != 0U) {
        if(ev->type == InputTypePress) {
            app->held_dirs_mask |= dir_bit;
            if(!app->preset_press_active) {
                app->preset_press_active = true;
                app->preset_press_key = ev->key;
            }
        } else if(ev->type == InputTypeRelease) {
            app->held_dirs_mask &= (uint8_t)~dir_bit;
            if(app->preset_press_active && app->preset_press_key == ev->key) {
                app->preset_press_active = false;
                uint8_t preset_slot = 0U;
                uint8_t keycode = 0U;
                const char* label = NULL;

                if(ev->key == InputKeyUp) {
                    preset_slot = app->preset_bank_high ? 5U : 1U;
                    keycode = app->preset_bank_high ? WIIM_KB_PRESET_5 : WIIM_KB_PRESET_1;
                    label = app->preset_bank_high ? "Preset 5" : "Preset 1";
                } else if(ev->key == InputKeyRight) {
                    preset_slot = app->preset_bank_high ? 6U : 2U;
                    keycode = app->preset_bank_high ? WIIM_KB_PRESET_6 : WIIM_KB_PRESET_2;
                    label = app->preset_bank_high ? "Preset 6" : "Preset 2";
                } else if(ev->key == InputKeyDown) {
                    preset_slot = app->preset_bank_high ? 7U : 3U;
                    keycode = app->preset_bank_high ? WIIM_KB_PRESET_7 : WIIM_KB_PRESET_3;
                    label = app->preset_bank_high ? "Preset 7" : "Preset 3";
                } else if(ev->key == InputKeyLeft) {
                    preset_slot = app->preset_bank_high ? 8U : 4U;
                    keycode = app->preset_bank_high ? WIIM_KB_PRESET_8 : WIIM_KB_PRESET_4;
                    label = app->preset_bank_high ? "Preset 8" : "Preset 4";
                }

                if(preset_slot != 0U) {
                    wiim_tap_keyboard_ex(app, keycode, label, preset_slot);
                }
            }
        }
        return;
    }

    if(ev->key == InputKeyOk) {
        // Deliberate 1000 ms OK hold returns to Media; pre-threshold release toggles bank calmly
        if(ev->type == InputTypePress) {
            app->ok_hold_active = true;
            app->ok_hold_fired = false;
            app->ok_hold_start_tick = furi_get_tick();
        } else if(ev->type == InputTypeRelease) {
            if(app->ok_hold_active && !app->ok_hold_fired) {
                app->ok_hold_active = false;
                app->preset_bank_high = !app->preset_bank_high;
                app->preset_bank_dirty =
                    wiim_peer_bank_pref_differs(&app->peer_record, app->preset_bank_high);
            } else {
                app->ok_hold_active = false;
                app->ok_hold_fired = false;
            }
        }
        return;
    }
}

static void wiim_handle_system_page(WiimRemoteApp* app, const InputEvent* ev) {
    if(ev->type == InputTypeShort || ev->type == InputTypeRepeat) {
        if(ev->key == InputKeyUp) {
            app->sys_cursor = (app->sys_cursor == 0U) ? (uint8_t)(WiimUiSysCount - 1) :
                                                        (uint8_t)(app->sys_cursor - 1U);
            return;
        } else if(ev->key == InputKeyDown) {
            app->sys_cursor = (uint8_t)((app->sys_cursor + 1U) % (uint8_t)WiimUiSysCount);
            return;
        }
    }

    if(ev->type != InputTypeShort) {
        return;
    }

    if(ev->key == InputKeyLeft || ev->key == InputKeyRight) {
        if(app->sys_cursor == (uint8_t)WiimUiSysAutoSleep) {
            wiim_step_auto_sleep(app, (ev->key == InputKeyLeft) ? -1 : 1);
        }
        return;
    }

    if(ev->key == InputKeyOk) {
        switch((WiimUiSysItem)app->sys_cursor) {
        case WiimUiSysStandby:
            if(wiim_tap_keyboard(app, WIIM_KB_STANDBY_TOGGLE, "Power")) {
                wiim_set_last_action(app, "Power Sent");
                wiim_haptic_tick(app);
                wiim_sync_ui(app, false);
            }
            break;
        case WiimUiSysBtPair:
            wiim_start_timed_hold(app, WiimHoldBtPair, WIIM_BT_PAIR_HOLD_MS);
            break;
        case WiimUiSysSleepNow:
            if(app->connected) {
                wiim_release_active_holds(app, true);
                wiim_flush_pending_tap(app, true);
                app->sleep_swallow_key_active = true;
                app->sleep_swallow_key = InputKeyOk;
                wiim_enter_connected_standby(app);
            } else if(!app->link_active && !wiim_hci_link_active(app)) {
                app->sleep_swallow_key_active = true;
                app->sleep_swallow_key = InputKeyOk;
                wiim_enter_disconnected_radio_sleep(app);
            } else {
                wiim_set_last_action(app, "Connecting");
            }
            break;
        case WiimUiSysAutoSleep:
            wiim_step_auto_sleep(app, 1);
            break;
        case WiimUiSysUnpair:
            wiim_clear_ui_press_state(app);
            app->confirm_unpair_open = true;
            break;
        case WiimUiSysCount:
        default:
            break;
        }
    }
}

static void wiim_handle_input(WiimRemoteApp* app, const InputEvent* event) {
    // Swallow trailing Short/Long/Repeat/Release from manual-sleep or View-2/View-3 wake key
    if(app->sleep_swallow_key_active && event->key == app->sleep_swallow_key) {
        if(event->type == InputTypeShort || event->type == InputTypeLong ||
           event->type == InputTypeRepeat) {
            return;
        } else if(event->type == InputTypeRelease) {
            app->sleep_swallow_key_active = false;
            return;
        } else if(event->type == InputTypePress) {
            app->sleep_swallow_key_active = false;
        }
    }

    // Global Back: deliberate 1000 ms hold exits cleanly from any state;
    // pre-threshold release wakes from sleep, dismisses modals, stops timed holds, or cycles view.
    if(event->key == InputKeyBack) {
        if(event->type == InputTypePress) {
            app->back_hold_active = true;
            app->back_hold_start_tick = furi_get_tick();
            if(app->sleep_state != WiimSleepNone) {
                // Defer wake until release so a 1000 ms hold exits silently without restarting ADV
                app->wake_consume_back_short = true;
            } else {
                app->last_activity_tick = app->back_hold_start_tick;
            }
            return;
        }
        if(event->type == InputTypeRelease) {
            if(!app->back_hold_active) {
                return;
            }
            app->back_hold_active = false;
            if(app->sleep_state != WiimSleepNone || app->wake_consume_back_short) {
                app->wake_consume_back_short = false;
                if(app->sleep_state == WiimSleepConnectedStandby) {
                    wiim_wake_from_connected_standby(app);
                } else if(app->sleep_state == WiimSleepDarkReconnect) {
                    wiim_wake_from_dark_reconnect(app);
                } else if(app->sleep_state == WiimSleepDisconnectedRadioOff) {
                    wiim_wake_from_disconnected_sleep(app);
                }
                return;
            }
            app->last_activity_tick = furi_get_tick();
            if(app->confirm_unpair_open) {
                app->confirm_unpair_open = false;
                return;
            }
            if(app->active_hold != WiimHoldNone) {
                wiim_stop_active_hold(app);
                return;
            }
            wiim_release_active_holds(app, true);
            wiim_clear_ui_press_state(app);
            app->page = (WiimUiPage)(((uint8_t)app->page + 1U) % (uint8_t)WiimUiPageCount);
            if(app->page == WiimUiPageSystem) {
                app->sys_cursor = (uint8_t)WiimUiSysStandby;
            }
            return;
        }
        // Ignore OS Short / Long (~420 ms) / Repeat on Back
        return;
    }

    // Wake handling from Connected Standby, Dark Reconnect, or Disconnected Radio Sleep (non-Back keys)
    if(app->sleep_state != WiimSleepNone) {
        if(event->type == InputTypeRelease || event->type == InputTypeRepeat) {
            return;
        }
        app->wake_consume_back_short = false;
        app->sleep_swallow_key_active = false;

        if(app->sleep_state == WiimSleepConnectedStandby) {
            wiim_wake_from_connected_standby(app);
        } else if(app->sleep_state == WiimSleepDarkReconnect) {
            wiim_wake_from_dark_reconnect(app);
        } else if(app->sleep_state == WiimSleepDisconnectedRadioOff) {
            wiim_wake_from_disconnected_sleep(app);
        }

        // On View 2 (Presets) and View 3 (System & Settings), swallow the waking key until
        // Release so blind wake never triggers a preset or bounces back into Sleep Now.
        if(wiim_state_should_swallow_wake_key((uint8_t)app->page)) {
            app->sleep_swallow_key_active = true;
            app->sleep_swallow_key = event->key;
            return;
        }
    } else {
        app->last_activity_tick = furi_get_tick();
        if(event->type == InputTypePress) {
            app->wake_consume_back_short = false;
        }
    }

    // Modal input interception (runs before page handlers)
    if(app->confirm_unpair_open) {
        if(event->type == InputTypeShort) {
            if(event->key == InputKeyLeft) {
                app->confirm_unpair_open = false;
            } else if(event->key == InputKeyRight || event->key == InputKeyOk) {
                app->confirm_unpair_open = false;
                app->resetting_ble = true;
                wiim_clear_ui_press_state(app);
                wiim_sync_ui(app, true);
                wiim_sync_led(app);
                wiim_reset_ble_pairing_local(app, WiimLocalWipeUserUnpair);
                wiim_drain_queued_inputs(app);
                wiim_clear_ui_press_state(app);
                app->back_hold_active = false;
                app->sleep_swallow_key_active = false;
                app->wake_consume_back_short = false;
                app->resetting_ble = false;
                wiim_sync_ui(app, true);
                wiim_sync_led(app);
            }
        }
        return;
    }

    if(app->active_hold != WiimHoldNone) {
        return;
    }

    if(app->page == WiimUiPageMedia) {
        wiim_handle_media_page(app, event);
    } else if(app->page == WiimUiPagePresets) {
        wiim_handle_presets_page(app, event);
    } else {
        wiim_handle_system_page(app, event);
    }
}

static void wiim_handle_unexpected_profile_stop(WiimRemoteApp* app) {
    FURI_LOG_W(TAG, "Custom BLE profile stopped unexpectedly; clearing handle and recovering");

    const bool had_timed_hold = (app->active_hold != WiimHoldNone);
    app->ble_profile = NULL;
    __atomic_store_n(&app->profile_alive, false, __ATOMIC_RELEASE);

    wiim_flush_pending_tap(app, false);
    wiim_release_active_holds(app, false);
    wiim_adv_timer_stop(app);
    wiim_extra_beacon_stop(app);

    app->bt_connected = false;
    app->link_active = false;
    app->link_encrypted = false;
    app->conn_handle = 0;
    app->vendor_telemetry_tx_valid = false;
    app->adv_grace_tracking = false;
    app->rebind_beacon_active = false;
    app->current_link_gap_suppressed = false;
    app->primary_adv_live = false;
    app->primary_adv_wait_active = false;
    app->primary_adv_wait_start_tick = 0U;
    app->pending_repair_local_wipe = false;
    app->pending_repair_wipe_tick = 0U;
    app->pending_peer_valid = false;
    app->numeric_compare_fallback = false;

    if(!app->running || app->resetting_ble || app->exiting) {
        if(app->sleep_state != WiimSleepNone) {
            app->sleep_state = WiimSleepNone;
            wiim_restore_sleep_backlight(app);
        }
        app->bt_status = furi_hal_bt_is_alive() ? BtStatusOff : BtStatusUnavailable;
        wiim_sync_connection_state(app);
        return;
    }

    wiim_apply_sleep_link_event(app, WiimSleepEventLinkDisconnected);

    const bool prev_bank_high = app->preset_bank_high;
    const bool prev_bank_dirty = app->preset_bank_dirty;
    bool needs_clean_key_store = false;
    bool keys_stat_error = false;
    wiim_probe_bt_keys_state(app, &needs_clean_key_store, &keys_stat_error);
    wiim_load_peer_record(app, &needs_clean_key_store, keys_stat_error);
    if(prev_bank_dirty) {
        app->preset_bank_high = prev_bank_high;
        app->preset_bank_dirty =
            wiim_peer_bank_pref_differs(&app->peer_record, app->preset_bank_high);
    }
    if(!app->is_bonded) {
        wiim_pending_clear(app);
    }

    bt_disconnect(app->bt);
    bt_keys_storage_set_storage_path(app->bt, APP_DATA_PATH(WIIM_BT_KEYS_STORAGE_NAME));
    if(needs_clean_key_store && furi_hal_bt_is_alive()) {
        FURI_LOG_W(
            TAG, "Reinitializing clean isolated v2 key store after unexpected profile stop");
        bt_forget_bonded_devices(app->bt);
        bt_disconnect(app->bt);
    } else if(needs_clean_key_store) {
        storage_simply_remove(app->storage, APP_DATA_PATH(WIIM_BT_KEYS_STORAGE_NAME));
    }

    __atomic_add_fetch(&app->profile_gen, 1U, __ATOMIC_SEQ_CST);
    __atomic_store_n(&app->hci_link_active, false, __ATOMIC_SEQ_CST);
    app->ble_profile = bt_profile_start(app->bt, ble_profile_wiim_remote, &app->profile_params);
    if(!app->ble_profile) {
        __atomic_store_n(&app->profile_alive, false, __ATOMIC_RELEASE);
        FURI_LOG_W(TAG, "Failed to restart WiiM BLE profile after unexpected stop");
        app->bt_status = BtStatusUnavailable;
        wiim_set_last_action(app, "BT Off");
        wiim_led_flash(app, WiimLedFlashError);
        wiim_sync_connection_state(app);
        return;
    }
    app->ble_profile_ever_started = true;

    wiim_sync_timeout_exit_mode(app);

    if(app->sleep_state == WiimSleepDisconnectedRadioOff) {
        if(furi_hal_bt_is_alive()) {
            furi_hal_bt_stop_advertising();
            app->bt_status = BtStatusOff;
        } else {
            app->bt_status = BtStatusUnavailable;
        }
    } else if(furi_hal_bt_is_alive()) {
        if(!furi_hal_bt_is_active()) {
            furi_hal_bt_start_advertising();
        }
        app->bt_status = furi_hal_bt_is_active() ? BtStatusAdvertising : BtStatusOff;
    } else {
        app->bt_status = BtStatusUnavailable;
    }

    if(app->sleep_state == WiimSleepNone) {
        app->last_activity_tick = furi_get_tick();
    }
    if(had_timed_hold) {
        wiim_set_last_action(app, "Disconnected");
        wiim_led_flash(app, WiimLedFlashError);
    }
    wiim_sync_connection_state(app);
    FURI_LOG_I(TAG, "Recovered WiiM BLE profile after unexpected stop");
}

static void wiim_process_event(WiimRemoteApp* app, const WiimEvent* msg) {
    if(msg->type == WiimEventTypePowerChanged) {
        wiim_poll_power_telemetry(app, true);
        return;
    }

    if(msg->type == WiimEventTypeTapRelease) {
        if(msg->gen != __atomic_load_n(&app->tap_timer_gen, __ATOMIC_SEQ_CST)) {
            return;
        }
        wiim_flush_pending_tap(app, true);
        return;
    }

    if(msg->type == WiimEventTypeHoldTimeout) {
        if(msg->gen != __atomic_load_n(&app->hold_timer_gen, __ATOMIC_SEQ_CST) ||
           app->active_hold == WiimHoldNone) {
            return;
        }
        const WiimHoldKind completed_hold = app->active_hold;
        wiim_release_active_holds(app, true);
        if(completed_hold == WiimHoldBtPair) {
            wiim_haptic_tick(app);
            wiim_led_flash(app, WiimLedFlashBtPairDone);
        }
        app->last_activity_tick = furi_get_tick();
        return;
    }

    if(msg->type == WiimEventTypeReplayPending) {
        if(msg->gen != __atomic_load_n(&app->replay_timer_gen, __ATOMIC_SEQ_CST)) {
            return;
        }
        if(app->connected && wiim_profile_is_alive(app) &&
           app->pending_action.kind != WiimPendingNone) {
            if(!wiim_state_pending_expired(
                   furi_get_tick(),
                   app->pending_action.queued_tick,
                   furi_ms_to_ticks(WIIM_PENDING_TTL_MS))) {
                const WiimPendingAction action = app->pending_action;
                wiim_pending_clear(app);
                app->last_activity_tick = furi_get_tick();
                if(action.kind == WiimPendingConsumerTap) {
                    wiim_tap_consumer(app, action.code, action.label);
                } else if(action.kind == WiimPendingKeyboardTap) {
                    if(wiim_tap_keyboard_ex(
                           app, (uint8_t)action.code, action.label, action.preset_slot) &&
                       action.code == WIIM_KB_STANDBY_TOGGLE) {
                        wiim_set_last_action(app, "Power Sent");
                        wiim_haptic_tick(app);
                    }
                }
            } else {
                wiim_pending_clear(app);
            }
        }
        return;
    }

    if(msg->type == WiimEventTypeAdvRefresh) {
        if(msg->gen != __atomic_load_n(&app->adv_timer_gen, __ATOMIC_SEQ_CST) ||
           app->sleep_state == WiimSleepDisconnectedRadioOff) {
            return;
        }
        if(!app->connected && !app->link_active && !wiim_hci_link_active(app) &&
           app->bt_status != BtStatusUnavailable) {
            if(furi_hal_bt_is_alive() && wiim_profile_is_alive(app)) {
                // Calling start_advertising() alone is a no-op in GapStateAdvLowPower
                // because furi_hal_bt_start_advertising() requires GapStateIdle.
                FURI_LOG_I(TAG, "Refreshing fast advertising cadence");
                // Re-check atomic hci_link_active and generation right before stopping
                // advertising so a concurrently accepted connection cannot be terminated.
                if(!wiim_hci_link_active(app) &&
                   msg->gen == __atomic_load_n(&app->adv_timer_gen, __ATOMIC_SEQ_CST)) {
                    furi_hal_bt_stop_advertising();
                    if(!wiim_hci_link_active(app) &&
                       msg->gen == __atomic_load_n(&app->adv_timer_gen, __ATOMIC_SEQ_CST)) {
                        furi_hal_bt_start_advertising();
                    }
                }
            } else {
                app->bt_status = BtStatusUnavailable;
                app->primary_adv_live = false;
                app->primary_adv_wait_active = false;
                app->primary_adv_wait_start_tick = 0U;
                wiim_sync_connection_state(app);
            }
        }
        return;
    }

    if(msg->type == WiimEventTypeBtStatus) {
        const BtStatus status = msg->data.bt_status;
        if(app->ble_profile != NULL && !__atomic_load_n(&app->profile_alive, __ATOMIC_ACQUIRE)) {
            wiim_handle_unexpected_profile_stop(app);
            return;
        }
        if(status == BtStatusOff) {
            if(app->sleep_state == WiimSleepDisconnectedRadioOff) {
                // Keep radio asleep until woken by a user button press
                app->bt_connected = false;
                app->link_active = false;
                app->link_encrypted = false;
                app->conn_handle = 0;
                app->primary_adv_live = false;
                app->primary_adv_wait_active = false;
                app->primary_adv_wait_start_tick = 0U;
                app->bt_status = (furi_hal_bt_is_alive() && wiim_profile_is_alive(app)) ?
                                     BtStatusOff :
                                     BtStatusUnavailable;
                wiim_sync_connection_state(app);
                return;
            }
            if(furi_hal_bt_is_active() || wiim_hci_link_active(app) || app->link_active) {
                // Ignore stale BtStatusOff queued during intentional 48 s stop+start refresh
                // (preserving primary_adv_live & extra beacon) or GAP-connect-suppressed stop
                return;
            }
            app->bt_connected = false;
            app->link_active = false;
            app->link_encrypted = false;
            app->conn_handle = 0;
            app->primary_adv_live = false;
            app->primary_adv_wait_active = false;
            app->primary_adv_wait_start_tick = 0U;
            wiim_apply_sleep_link_event(app, WiimSleepEventLinkDisconnected);
            if(!furi_hal_bt_is_alive() || !wiim_profile_is_alive(app)) {
                app->bt_status = BtStatusUnavailable;
                wiim_sync_connection_state(app);
            } else {
                app->bt_status = BtStatusOff;
                wiim_sync_connection_state(app);
                FURI_LOG_W(TAG, "BLE radio reported off; re-enabling fast advertising");
                furi_hal_bt_start_advertising();
                if(furi_hal_bt_is_active()) {
                    app->bt_status = BtStatusAdvertising;
                    wiim_sync_connection_state(app);
                }
            }
        } else if(status == BtStatusConnected) {
            app->bt_status = BtStatusConnected;
            app->bt_connected = true;
            app->primary_adv_live = false;
            app->primary_adv_wait_active = false;
            app->primary_adv_wait_start_tick = 0U;
            app->adv_grace_tracking = false;
            app->rebind_beacon_active = false;
            const bool link_ready =
                wiim_state_is_link_ready(app->link_active, app->link_encrypted, app->bt_connected);
            wiim_apply_sleep_link_event(
                app, link_ready ? WiimSleepEventLinkReady : WiimSleepEventAclConnected);
            wiim_sync_connection_state(app);
        } else if(status == BtStatusAdvertising) {
            if(app->sleep_state == WiimSleepDisconnectedRadioOff || app->connected ||
               app->link_active || wiim_hci_link_active(app)) {
                return;
            }
            app->bt_status = BtStatusAdvertising;
            app->bt_connected = false;
            app->primary_adv_live = true;
            app->primary_adv_wait_active = false;
            app->primary_adv_wait_start_tick = 0U;
            wiim_sync_connection_state(app);
        } else {
            app->bt_status = BtStatusUnavailable;
            app->bt_connected = false;
            app->link_active = false;
            app->link_encrypted = false;
            app->primary_adv_live = false;
            app->primary_adv_wait_active = false;
            app->primary_adv_wait_start_tick = 0U;
            if(!furi_hal_bt_is_alive()) {
                __atomic_store_n(&app->hci_link_active, false, __ATOMIC_SEQ_CST);
            }
            app->conn_handle = 0;
            wiim_apply_sleep_link_event(app, WiimSleepEventLinkDisconnected);
            wiim_sync_connection_state(app);
        }
        return;
    }

    if(msg->type == WiimEventTypeBleLink) {
        if(msg->gen != __atomic_load_n(&app->profile_gen, __ATOMIC_SEQ_CST)) {
            return;
        }
        const WiimBleLinkEvent* ev = &msg->data.ble_link;
        switch(ev->type) {
        case WiimBleLinkEventConnected:
            if(ev->status == 0) {
                FURI_LOG_I(
                    TAG,
                    "ACL connected (handle=0x%04X, gap_suppressed=%u)",
                    ev->conn_handle,
                    (unsigned)ev->gap_connect_suppressed);
                app->bt_connected = false;
                app->link_active = true;
                app->link_encrypted = false;
                app->conn_handle = ev->conn_handle;
                app->primary_adv_live = false;
                app->primary_adv_wait_active = false;
                app->primary_adv_wait_start_tick = 0U;
                app->adv_grace_tracking = false;
                app->rebind_beacon_active = false;
                wiim_apply_sleep_link_event(app, WiimSleepEventAclConnected);
                if(ev->has_peer_addr) {
                    app->pending_peer_addr_type = ev->peer_addr_type;
                    memcpy(app->pending_peer_addr, ev->peer_addr, sizeof(app->pending_peer_addr));
                    app->pending_peer_valid = true;
                } else {
                    app->pending_peer_valid = false;
                }
                if(ev->gap_connect_suppressed) {
                    app->current_link_gap_suppressed = true;
                    // Transition gap->state from GapStateAdv* to GapStateIdle
                    // without calling aci_gap_terminate(..., 0x13).
                    furi_hal_bt_stop_advertising();
                } else {
                    app->current_link_gap_suppressed = false;
                }
                app->action_toast_active = false;
                wiim_adv_timer_stop(app);
            } else {
                FURI_LOG_W(TAG, "ACL connect failed (status=0x%02X)", ev->status);
                app->pending_peer_valid = false;
                app->current_link_gap_suppressed = false;
                wiim_set_last_action(app, "Conn. Failed");
                wiim_led_flash(app, WiimLedFlashError);
            }
            wiim_sync_connection_state(app);
            break;

        case WiimBleLinkEventEncrypted:
            if(ev->status == 0 && ev->enc_enabled != 0) {
                if(!app->link_active || app->conn_handle == 0 ||
                   ev->conn_handle == app->conn_handle) {
                    FURI_LOG_I(
                        TAG,
                        "Link encrypted (handle=0x%04X, enc=%u)",
                        ev->conn_handle,
                        ev->enc_enabled);
                    app->link_active = true;
                    app->conn_handle = ev->conn_handle;
                    app->link_encrypted = true;
                    wiim_apply_sleep_link_event(app, WiimSleepEventLinkReady);
                    wiim_commit_pending_peer(app);
                    app->action_toast_active = false;
                }
            } else if(ev->status == 0 && ev->enc_enabled == 0) {
                if(!app->link_active || app->conn_handle == 0 ||
                   ev->conn_handle == app->conn_handle) {
                    FURI_LOG_W(TAG, "Link encryption disabled (handle=0x%04X)", ev->conn_handle);
                    app->link_encrypted = false;
                    wiim_apply_sleep_link_event(app, WiimSleepEventLinkDisconnected);
                }
            } else {
                FURI_LOG_W(
                    TAG,
                    "Link encryption failed (handle=0x%04X, status=0x%02X)",
                    ev->conn_handle,
                    ev->status);
                app->link_encrypted = false;
                wiim_apply_sleep_link_event(app, WiimSleepEventLinkDisconnected);
                wiim_set_last_action(app, "Pair Error");
                wiim_led_flash(app, WiimLedFlashError);
            }
            wiim_sync_connection_state(app);
            break;

        case WiimBleLinkEventPairingComplete:
            if(ev->status == 0) {
                FURI_LOG_I(TAG, "Pairing complete (handle=0x%04X)", ev->conn_handle);
                app->link_active = true;
                app->conn_handle = ev->conn_handle;
                app->link_encrypted = true;
                wiim_apply_sleep_link_event(app, WiimSleepEventLinkReady);
                wiim_commit_pending_peer(app);
                app->action_toast_active = false;
            } else {
                FURI_LOG_W(
                    TAG,
                    "Pairing failed (handle=0x%04X, status=0x%02X, reason=0x%02X)",
                    ev->conn_handle,
                    ev->status,
                    ev->reason);
                app->link_encrypted = false;
                wiim_apply_sleep_link_event(app, WiimSleepEventLinkDisconnected);
                wiim_set_last_action(app, (ev->status == 0x01U) ? "Pair Timeout" : "Pair Failed");
                wiim_led_flash(app, WiimLedFlashError);
            }
            wiim_sync_connection_state(app);
            break;

        case WiimBleLinkEventNumericCompare:
            FURI_LOG_I(
                TAG,
                "Numeric compare requested (handle=0x%04X, code=%06lu); disarming timeout-exit for native system dialog",
                ev->conn_handle,
                (unsigned long)ev->numeric_value);
            app->numeric_compare_fallback = true;
            wiim_sync_timeout_exit_mode(app);
            wiim_apply_sleep_link_event(app, WiimSleepEventNumericCompare);
            wiim_sync_connection_state(app);
            break;

        case WiimBleLinkEventBondLost: {
            const WiimBondLostAction bond_action =
                wiim_state_classify_bond_lost(app->current_link_gap_suppressed);
            if(bond_action == WiimBondLostActionSelfHealWipe) {
                FURI_LOG_W(
                    TAG,
                    "Bond lost (0x0405) on GAP-suppressed link (stale handle); running immediate self-heal local wipe");
                wiim_reset_ble_pairing_local(app, WiimLocalWipeSuppressedBondLost);
            } else {
                FURI_LOG_W(
                    TAG,
                    "Bond lost (0x0405) on unsuppressed link; keeping soft fallback for in-flight aci_gap_allow_rebond");
                app->bond_lost_fallback = true;
                app->adv_grace_tracking = false;
                app->rebind_beacon_active = false;
                app->peer_record.flags = WIIM_PEER_FLAG_BOND_LOST_FALLBACK;
                wiim_sync_timeout_exit_mode(app);
                wiim_save_peer_record(app);
                if(app->sleep_state == WiimSleepNone) {
                    app->last_activity_tick = furi_get_tick();
                    wiim_set_last_action(app, "Pair Lost");
                    wiim_led_flash(app, WiimLedFlashError);
                }
                wiim_sync_connection_state(app);
            }
            break;
        }

        case WiimBleLinkEventDisconnected:
            if(ev->status == 0 && (!app->link_active || app->conn_handle == 0 ||
                                   ev->conn_handle == app->conn_handle)) {
                FURI_LOG_I(
                    TAG,
                    "ACL disconnected (handle=0x%04X, reason=0x%02X)",
                    ev->conn_handle,
                    ev->reason);
                const bool was_suppressed = app->current_link_gap_suppressed;
                app->current_link_gap_suppressed = false;
                app->primary_adv_live = false;
                app->primary_adv_wait_active = false;
                app->primary_adv_wait_start_tick = 0U;
                app->pending_peer_valid = false;
                app->adv_grace_tracking = false;
                app->rebind_beacon_active = false;
                app->bt_connected = false;
                app->link_active = false;
                app->link_encrypted = false;
                app->conn_handle = 0;

                const bool radio_alive = furi_hal_bt_is_alive();
                const bool profile_alive = wiim_profile_is_alive(app);
                const WiimDisconnectAction disc_action = wiim_state_eval_disconnect(
                    app->pending_repair_local_wipe,
                    was_suppressed,
                    app->running,
                    radio_alive,
                    profile_alive,
                    app->sleep_state);

                wiim_apply_sleep_link_event(app, WiimSleepEventLinkDisconnected);

                if(disc_action == WiimDisconnectActionRunRepairWipe) {
                    app->pending_repair_local_wipe = false;
                    FURI_LOG_I(
                        TAG,
                        "Host Repair ACL closed; executing clean post-disconnect local bond wipe");
                    wiim_reset_ble_pairing_local(app, WiimLocalWipeHostRepair);
                    break;
                }

                wiim_refresh_cccd_state(app);
                wiim_sync_timeout_exit_mode(app);

                if(disc_action == WiimDisconnectActionDelayAndRestartAdv) {
                    // Wait 5 ms so firmware ble_event_app_notification() finishes its
                    // post-disconnect window with gap->enable_adv == 0 before restarting ADV.
                    furi_delay_ms(WIIM_SUPPRESSED_DISC_SETTLE_MS);
                    if(!wiim_hci_link_active(app) && furi_hal_bt_is_alive() &&
                       wiim_profile_is_alive(app)) {
                        furi_hal_bt_start_advertising();
                        app->bt_status = furi_hal_bt_is_active() ? BtStatusAdvertising :
                                                                   BtStatusOff;
                    }
                    app->primary_adv_live = false;
                    app->primary_adv_wait_active = false;
                    app->primary_adv_wait_start_tick = 0U;
                } else if(disc_action == WiimDisconnectActionAdoptFirmwareAdv) {
                    if(app->bt_status == BtStatusConnected ||
                       (app->bt_status == BtStatusOff && furi_hal_bt_is_active())) {
                        app->bt_status = furi_hal_bt_is_active() ? BtStatusAdvertising :
                                                                   BtStatusOff;
                    }
                    app->primary_adv_live = false;
                    app->primary_adv_wait_active = false;
                    app->primary_adv_wait_start_tick = 0U;
                } else {
                    app->primary_adv_live = false;
                    app->primary_adv_wait_active = false;
                    app->primary_adv_wait_start_tick = 0U;
                    if(!radio_alive || !profile_alive) {
                        app->bt_status = BtStatusUnavailable;
                    } else if(app->sleep_state == WiimSleepDisconnectedRadioOff) {
                        app->bt_status = BtStatusOff;
                    }
                }

                wiim_sync_connection_state(app);
            }
            break;

        case WiimBleLinkEventOadVersionProbe:
            if(wiim_profile_is_alive(app)) {
                wiim_ble_send_oad_version(app->ble_profile);
            }
            break;

        case WiimBleLinkEventVendorPowerQuery:
            if(wiim_profile_is_alive(app)) {
                const WiimPowerTelemetry telemetry = wiim_sample_power_telemetry();
                app->battery_pct = telemetry.battery_pct;
                app->power_status = telemetry.power_status;
                app->battery_adc = telemetry.battery_adc;
                app->last_battery_tick = furi_get_tick();
                app->battery_sampled = true;
                wiim_send_vendor_power_telemetry(app, &telemetry);
                FURI_LOG_I(
                    TAG,
                    "Vendor power telemetry sent (bat=%u%%, pwr=0x%02X, adc=%u)",
                    (unsigned)telemetry.battery_pct,
                    (unsigned)telemetry.power_status,
                    (unsigned)telemetry.battery_adc);
            }
            break;

        case WiimBleLinkEventVendorDoubleClickQuery:
            if(wiim_profile_is_alive(app)) {
                wiim_ble_send_vendor_double_click_status(app->ble_profile, false);
                FURI_LOG_I(TAG, "Vendor double-click status sent (disabled=0)");
            }
            break;

        case WiimBleLinkEventVendorRepairRequest:
            if(!wiim_state_should_accept_repair_request(
                   app->running,
                   app->exiting,
                   app->connected,
                   app->link_active,
                   app->link_encrypted,
                   app->conn_handle,
                   ev->conn_handle)) {
                FURI_LOG_W(
                    TAG,
                    "Ignoring unauthenticated/stale 0xFCC2 Repair event (handle=0x%04X, active=0x%04X, conn=%u, enc=%u)",
                    (unsigned)ev->conn_handle,
                    (unsigned)app->conn_handle,
                    (unsigned)app->connected,
                    (unsigned)app->link_encrypted);
                break;
            }
            if(wiim_profile_is_alive(app)) {
                wiim_ble_send_vendor_repair_ack(app->ble_profile);
            }
            FURI_LOG_W(
                TAG,
                "Host Repair (unbind) received on 0xFCC2; replied Rep\\x01 and armed post-disconnect local wipe");
            app->bond_lost_fallback = true;
            app->adv_grace_tracking = false;
            app->rebind_beacon_active = false;
            app->peer_record.flags = WIIM_PEER_FLAG_BOND_LOST_FALLBACK;
            wiim_sync_timeout_exit_mode(app);
            wiim_save_peer_record(app);
            app->pending_repair_local_wipe = true;
            app->pending_repair_wipe_tick = furi_get_tick();
            if(app->sleep_state == WiimSleepNone) {
                app->last_activity_tick = app->pending_repair_wipe_tick;
                wiim_set_last_action(app, "Pair Lost");
                wiim_led_flash(app, WiimLedFlashError);
            }
            wiim_sync_connection_state(app);
            break;

        case WiimBleLinkEventProfileStopped:
            wiim_handle_unexpected_profile_stop(app);
            break;
        }
        return;
    }

    if(msg->type == WiimEventTypeInput) {
        wiim_handle_input(app, &msg->data.input);
    }
}

int32_t wiim_remote_app(void* p) {
    UNUSED(p);

    WiimRemoteApp* app = malloc(sizeof(WiimRemoteApp));
    furi_check(app);
    memset(app, 0, sizeof(WiimRemoteApp));
    app->running = true;
    app->page = WiimUiPageMedia;
    app->bt_status = BtStatusOff;
    app->header_state = WiimHeaderOff;
    app->sleep_state = WiimSleepNone;
    app->auto_sleep_preset = WiimAutoSleep45s;
    app->bond_lost_fallback = false;
    app->numeric_compare_fallback = false;
    wiim_peer_init_defaults(&app->peer_record, WiimAutoSleep45s, false);
    app->last_activity_tick = furi_get_tick();

    app->profile_params.link_event_cb = wiim_ble_link_event_callback;
    app->profile_params.link_event_context = app;
    app->profile_params.profile_alive_out = &app->profile_alive;

    app->ui_mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    furi_check(app->ui_mutex);
    app->event_queue = furi_message_queue_alloc(WIIM_EVENT_QUEUE_SIZE, sizeof(WiimEvent));
    furi_check(app->event_queue);
    app->hold_timer = furi_timer_alloc(wiim_hold_timer_callback, FuriTimerTypeOnce, app);
    furi_check(app->hold_timer);
    app->adv_refresh_timer =
        furi_timer_alloc(wiim_adv_refresh_timer_callback, FuriTimerTypePeriodic, app);
    furi_check(app->adv_refresh_timer);
    app->replay_timer = furi_timer_alloc(wiim_replay_timer_callback, FuriTimerTypeOnce, app);
    furi_check(app->replay_timer);
    app->tap_release_timer =
        furi_timer_alloc(wiim_tap_release_timer_callback, FuriTimerTypeOnce, app);
    furi_check(app->tap_release_timer);
    app->storage = furi_record_open(RECORD_STORAGE);
    app->gui = furi_record_open(RECORD_GUI);
    app->bt = furi_record_open(RECORD_BT);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);
    app->power = furi_record_open(RECORD_POWER);
    FuriPubSub* power_pubsub = power_get_pubsub(app->power);
    if(power_pubsub) {
        app->power_sub = furi_pubsub_subscribe(power_pubsub, wiim_power_pubsub_callback, app);
    }

    app->view_port = view_port_alloc();
    furi_check(app->view_port);
    view_port_draw_callback_set(app->view_port, wiim_render_callback, app);
    view_port_input_callback_set(app->view_port, wiim_input_callback, app->event_queue);

    bool needs_clean_key_store = false;
    bool keys_stat_error = false;
    wiim_probe_bt_keys_state(app, &needs_clean_key_store, &keys_stat_error);
    wiim_load_peer_record(app, &needs_clean_key_store, keys_stat_error);
    FURI_LOG_I(
        TAG,
        "Startup bond state: bonded=%u, cccds=%u, peer=%u, clean_init=%u, bond_lost=%u, auto_sleep=%u, bank_high=%u",
        (unsigned)app->is_bonded,
        (unsigned)app->has_persisted_cccds,
        (unsigned)app->peer_record.has_addr,
        (unsigned)needs_clean_key_store,
        (unsigned)app->bond_lost_fallback,
        (unsigned)app->auto_sleep_preset,
        (unsigned)app->preset_bank_high);

    // Preserve any pre-existing user extra-beacon state BEFORE bt_profile_start(),
    // since furi_hal_bt_reinit() -> gap_extra_beacon_init() resets Started -> Stopped.
    wiim_extra_beacon_snapshot(app);

    // Switch BLE stack to our custom WiiM Remote 2 profile.
    // Keep active-link disconnect + 200 ms settle when active, then unconditionally
    // execute a synchronous BtSrv FIFO barrier before switching the key-storage path
    // so no queued default-profile NVM flush can overwrite .wiim_bt.keys.
    if(furi_hal_bt_is_active()) {
        bt_disconnect(app->bt);
        furi_delay_ms(200);
    }
    bt_disconnect(app->bt);
    bt_keys_storage_set_storage_path(app->bt, APP_DATA_PATH(WIIM_BT_KEYS_STORAGE_NAME));
    bool clean_store_pending = needs_clean_key_store;
    if(clean_store_pending && furi_hal_bt_is_alive()) {
        // Initialize clean 44-byte .wiim_bt.keys without inheriting /int/.bt.keys SRAM2 records
        FURI_LOG_I(TAG, "Initializing clean isolated v2 key store");
        bt_forget_bonded_devices(app->bt);
        bt_disconnect(app->bt);
        clean_store_pending = false;
    }
    bt_set_status_changed_callback(app->bt, wiim_bt_status_callback, app);

    app->primary_adv_live = false;
    app->primary_adv_wait_active = false;
    app->primary_adv_wait_start_tick = 0U;
    __atomic_add_fetch(&app->profile_gen, 1U, __ATOMIC_SEQ_CST);
    app->ble_profile = bt_profile_start(app->bt, ble_profile_wiim_remote, &app->profile_params);
    if(app->ble_profile) {
        app->ble_profile_ever_started = true;
    } else {
        __atomic_store_n(&app->profile_alive, false, __ATOMIC_RELEASE);
        FURI_LOG_W(TAG, "Failed to start WiiM BLE profile at launch; entering BT Off state");
    }
    if(clean_store_pending && furi_hal_bt_is_alive()) {
        // Radio coprocessor became alive during profile start; run clean store init
        // and restart profile so Core2 ER/IR match the newly generated root keys.
        FURI_LOG_I(TAG, "Deferred clean v2 key-store init after radio startup");
        bt_forget_bonded_devices(app->bt);
        bt_disconnect(app->bt);
        clean_store_pending = false;
        app->primary_adv_live = false;
        app->primary_adv_wait_active = false;
        app->primary_adv_wait_start_tick = 0U;
        __atomic_add_fetch(&app->profile_gen, 1U, __ATOMIC_SEQ_CST);
        wiim_profile_prepare_stop(app);
        __atomic_store_n(&app->hci_link_active, false, __ATOMIC_SEQ_CST);
        app->ble_profile =
            bt_profile_start(app->bt, ble_profile_wiim_remote, &app->profile_params);
        if(app->ble_profile) {
            app->ble_profile_ever_started = true;
        } else {
            __atomic_store_n(&app->profile_alive, false, __ATOMIC_RELEASE);
            FURI_LOG_W(TAG, "Failed to restart WiiM BLE profile after deferred clean init");
        }
    }
    if(clean_store_pending) {
        // Radio remained unavailable; remove stale v1/invalid key file so next BLE-active
        // launch initializes a clean isolated v2 key store.
        storage_simply_remove(app->storage, APP_DATA_PATH(WIIM_BT_KEYS_STORAGE_NAME));
    }
    wiim_sync_timeout_exit_mode(app);

    if(wiim_profile_is_alive(app) && furi_hal_bt_is_alive()) {
        if(!furi_hal_bt_is_active()) {
            furi_hal_bt_start_advertising();
        }
        app->bt_status = furi_hal_bt_is_active() ? BtStatusAdvertising : BtStatusOff;
    } else {
        app->bt_status = BtStatusUnavailable;
    }

    app->last_activity_tick = furi_get_tick();
    // Seed initial thread-safe UI model snapshot before attaching ViewPort
    wiim_sync_ui(app, true);
    // Attach ViewPort AFTER blocking Core2 profile initialization to avoid ViewPort lockup warning
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);
    app->view_port_attached = true;
    wiim_sync_connection_state(app);

    WiimEvent msg;
    while(app->running) {
        const uint32_t timeout = wiim_get_loop_timeout_ticks(app);
        if(furi_message_queue_get(app->event_queue, &msg, timeout) == FuriStatusOk) {
            wiim_process_event(app, &msg);
        }
        if(!app->running) {
            break;
        }
        wiim_check_pending_repair_wipe(app);
        wiim_check_primary_adv_recovery(app);
        wiim_check_idle_sleep(app);
        wiim_check_rebind_beacon(app);
        wiim_check_button_holds(app);
        if(app->running) {
            wiim_sync_ui(app, false);
            wiim_sync_led(app);
        }
    }

    // Flush lazy exit-time UI preferences (preset_bank_high) only if dirty on exit.
    app->exiting = true;
    if(app->preset_bank_dirty) {
        if(wiim_save_peer_record(app)) {
            app->preset_bank_dirty = false;
        }
    }
    const bool was_link_up = app->connected || app->link_active || wiim_hci_link_active(app);
    const bool skip_bt_disconnect = app->current_link_gap_suppressed;

    if(app->power_sub) {
        furi_pubsub_unsubscribe(power_get_pubsub(app->power), app->power_sub);
        app->power_sub = NULL;
    }
    wiim_adv_timer_stop(app);
    __atomic_add_fetch(&app->hold_timer_gen, 1U, __ATOMIC_SEQ_CST);
    furi_timer_stop(app->hold_timer);
    __atomic_add_fetch(&app->tap_timer_gen, 1U, __ATOMIC_SEQ_CST);
    furi_timer_stop(app->tap_release_timer);
    app->pending_tap_release = WiimTapReleaseNone;
    app->tap_press_tick = 0U;
    wiim_pending_clear(app);
    wiim_extra_beacon_stop(app);

    app->led_applied = WiimLedBaseOff;
    app->led_connect_confirm_active = false;
    app->led_holdoff_active = false;
    notification_message(app->notifications, &sequence_blink_stop);
    wiim_restore_sleep_backlight(app);

    bt_set_status_changed_callback(app->bt, NULL, NULL);
    if(!skip_bt_disconnect) {
        bt_disconnect(app->bt);
        if(was_link_up) {
            // Poll atomic hci_link_active up to 800 ms (10 ms step) for actual
            // HCI_DISCONNECTION_COMPLETE (0x05), plus a 100 ms settle window for
            // Core2 SHCI 0x9202 -> BtMessageTypeKeysStorageUpdated enqueue.
            const uint32_t disc_start = furi_get_tick();
            const uint32_t disc_timeout = furi_ms_to_ticks(WIIM_EXIT_DISC_WAIT_MS);
            while(wiim_hci_link_active(app) &&
                  !wiim_state_tick_elapsed(furi_get_tick(), disc_start, disc_timeout)) {
                furi_delay_ms(WIIM_EXIT_DISC_POLL_MS);
            }
            furi_delay_ms(WIIM_EXIT_NVM_SETTLE_MS);
        }
    }

    // Snapshot whether our custom profile is currently live BEFORE quiescing/clearing it.
    const bool had_profile = wiim_profile_is_alive(app);
    wiim_profile_prepare_stop(app);

    // Only install the temporary .fap NVM quiesce callback when our custom profile was
    // actually live (and will be torn down by bt_profile_restore_default below). Never
    // write a .fap function pointer into ble_glue when BT was disabled or startup failed.
    if(had_profile && furi_hal_bt_is_alive() && furi_hal_bt_is_gatt_gap_supported()) {
        furi_hal_bt_set_key_storage_change_callback(wiim_noop_key_storage_cb, NULL);
    }
    bt_disconnect(app->bt);

    bt_keys_storage_set_default_path(app->bt);
    if(had_profile) {
        bool restored = false;
        for(uint8_t attempt = 0U; attempt < WIIM_EXIT_RESTORE_MAX_ATTEMPTS; attempt++) {
            if(attempt > 0U) {
                FURI_LOG_W(
                    TAG,
                    "Retrying default BLE profile restore on exit (attempt %u/%u)",
                    (unsigned)(attempt + 1U),
                    (unsigned)WIIM_EXIT_RESTORE_MAX_ATTEMPTS);
                furi_delay_ms(WIIM_EXIT_RESTORE_RETRY_MS);
                bt_disconnect(app->bt);
            }
            if(bt_profile_restore_default(app->bt)) {
                restored = true;
                break;
            }
        }
        if(!restored) {
            FURI_LOG_W(
                TAG,
                "Failed to restore default BLE profile on exit after %u attempts",
                (unsigned)WIIM_EXIT_RESTORE_MAX_ATTEMPTS);
        }
    } else if(app->ble_profile_ever_started && furi_hal_bt_is_alive()) {
        if(!bt_profile_restore_default(app->bt)) {
            FURI_LOG_W(TAG, "Best-effort default BLE profile restore failed after prior stop");
        }
    }
    __atomic_store_n(&app->hci_link_active, false, __ATOMIC_SEQ_CST);
    wiim_extra_beacon_restore_saved(app);

    app->view_port_attached = false;
    gui_remove_view_port(app->gui, app->view_port);
    view_port_free(app->view_port);
    furi_mutex_free(app->ui_mutex);
    furi_timer_free(app->tap_release_timer);
    furi_timer_free(app->replay_timer);
    furi_timer_free(app->adv_refresh_timer);
    furi_timer_free(app->hold_timer);
    furi_message_queue_free(app->event_queue);

    furi_record_close(RECORD_POWER);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_BT);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_STORAGE);
    free(app);

    return 0;
}
