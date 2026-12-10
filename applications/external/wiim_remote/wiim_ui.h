#pragma once

#include <gui/canvas.h>
#include <stdbool.h>
#include <stdint.h>

#define WIIM_UI_ACTION_MAX_LEN 24

#define WIIM_UI_POWER_UNPLUGGED (0x00U)
#define WIIM_UI_POWER_CHARGING  (0x01U)
#define WIIM_UI_POWER_FULL      (0x11U)

typedef enum {
    WiimUiPageMedia = 0,
    WiimUiPagePresets = 1,
    WiimUiPageSystem = 2,
    WiimUiPageCount = 3,
} WiimUiPage;

typedef enum {
    WiimUiLinkConnected = 0,
    WiimUiLinkStandby,
    WiimUiLinkSleeping,
    WiimUiLinkLinking,
    WiimUiLinkPairingAdv,
    WiimUiLinkReconnectAdv,
    WiimUiLinkOff,
    WiimUiLinkUnavailable,
} WiimUiLinkState;

typedef enum {
    WiimUiDirBitUp = (1u << 0),
    WiimUiDirBitDown = (1u << 1),
    WiimUiDirBitLeft = (1u << 2),
    WiimUiDirBitRight = (1u << 3),
    WiimUiDirBitOk = (1u << 4),
} WiimUiDirBits;

typedef enum {
    WiimUiAltNone = 0,
    WiimUiAltMute,
    WiimUiAltSource,
} WiimUiAltGlyph;

typedef enum {
    WiimUiSysStandby = 0, /* Label: "WiiM Power"    | Badge: "On/Off" */
    WiimUiSysBtPair = 1, /* Label: "BT Audio Pair" | Badge: "Hold 3s" */
    WiimUiSysSleepNow = 2, /* Label: "Sleep Now"     | Badge: ">" */
    WiimUiSysAutoSleep = 3, /* Label: "Auto Sleep"    | Badge: "<15s>".."<Off>" */
    WiimUiSysUnpair = 4, /* Label: "Unpair Remote" | Badge: "Paired"/"None" */
    WiimUiSysCount = 5,
} WiimUiSysItem;

typedef enum {
    WiimUiAutoSleep45s = 0, /* Default (on-disk 0): 45 s Sleeping / 90 s Deep Sleep */
    WiimUiAutoSleep15s = 1, /* Fast:                15 s Sleeping / 45 s Deep Sleep */
    WiimUiAutoSleep2m = 2, /* Relaxed:            120 s Sleeping / 180 s Deep Sleep */
    WiimUiAutoSleep5m = 3, /* Desk:               300 s Sleeping / 300 s Deep Sleep */
    WiimUiAutoSleepOff = 4, /* Disabled:             0 s (manual Sleep Now still works) */
    WiimUiAutoSleepCount = 5,
} WiimUiAutoSleepPreset;

typedef enum {
    WiimUiModalNone = 0,
    WiimUiModalHoldProgress,
    WiimUiModalConfirmUnpair,
    WiimUiModalResetting,
} WiimUiModal;

typedef struct {
    WiimUiPage page;
    WiimUiLinkState link_state;
    WiimUiModal modal;

    uint8_t battery_pct; /* 0..100 */
    uint8_t power_status; /* WIIM_UI_POWER_UNPLUGGED (0x00), CHARGING (0x01), FULL (0x11) */
    bool bt_pill_filled; /* true when connected or sleeping with ACL alive; hollow otherwise */

    /* Directional press highlights & progressive holds */
    uint8_t active_dirs; /* bitmask of WiimUiDirBits currently illuminated */
    uint8_t ok_hold_radius; /* 0 when idle; 1..10 progressive radial fill during OK hold */
    uint8_t left_hold_radius; /* 0 when idle; 1..8 progressive radial fill during Media Left hold */
    uint8_t
        right_hold_radius; /* 0 when idle; 1..8 progressive radial fill during Media Right hold */
    uint8_t back_hold_pct; /* 0 when idle/asleep; 1..100 during awake Back hold (200..1000 ms) */
    WiimUiAltGlyph alt_glyph; /* temporary Mute / Source icon swap on Media L/R long-press */

    /* Transient action feedback / queued command state */
    bool toast_active; /* true while recent alert/confirmation notice is active */
    bool action_queued; /* true when a pending first-press action is buffered */
    char action_text[WIIM_UI_ACTION_MAX_LEN];

    /* Page 2 (Presets 1..8) */
    bool preset_bank_high; /* false = 1..4, true = 5..8 */
    uint8_t last_preset; /* 0 = none, 1..8 = last triggered preset slot */

    /* Page 3 (System & Settings) */
    uint8_t sys_cursor; /* 0 .. WiimUiSysCount - 1 */
    bool is_bonded;
    uint8_t auto_sleep_preset; /* WiimUiAutoSleepPreset (0 = 45s default) */

    /* Modal payloads */
    uint8_t hold_progress_pct; /* 0..100 during BT Audio Pair (3s) */
} WiimUiModel;

void wiim_ui_render(Canvas* canvas, const WiimUiModel* model);
