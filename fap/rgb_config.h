/*
 * 5Ghost WiFi Lab — FAP RGB Pro configuration, 16-preset hardware-calibrated
 * palette, #RRGGBB codec, 3-slot custom color mapping, key=value persistence
 * (backward-compatible with legacy 4-key rgb.txt), UART single/batch command
 * formatting with legacy firmware fallback, capability detection, and Flipper
 * LED gating.
 *
 * Pure C11 with zero Flipper SDK dependencies so it compiles cleanly under
 * both ufbt (ARM Cortex-M4) and host clang (-std=c11 -Wall -Wextra -Werror -pedantic).
 *
 * Enum numeric values MUST stay 1:1 aligned with firmware/5ghost-fw/src/rgb/rgb_engine.h.
 *
 * Copyright (c) 2026 PINGEQUA. Clean-room original.
 */
#ifndef G5_RGB_CONFIG_H
#define G5_RGB_CONFIG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Persistent settings path under Catalog-compliant apps_data directory. */
#define G5_RGB_CONFIG_PATH "/ext/apps_data/5ghost_wifi_lab/rgb.txt"

/* IDENT caps= characters advertising BW16 RGB and RGB Pro protocol support. */
#define G5_RGB_CAP_CHAR     'R'
#define G5_RGB_PRO_CAP_CHAR 'P'

/* Default custom Idle / Signature RGB color: Ice Cyan (#00DCFF). */
#define G5_RGB_DEFAULT_CUSTOM_R     0x00u
#define G5_RGB_DEFAULT_CUSTOM_G     0xDCu
#define G5_RGB_DEFAULT_CUSTOM_B     0xFFu
#define G5_RGB_DEFAULT_CUSTOM_RGB24 0x00DCFFu

/* Number of hardware-calibrated preset colors stored in Flash (.rodata). */
#define G5_RGB_PRESET_COUNT 16u

/* Recommended minimum caller buffer sizes (including trailing NUL). */
#define G5_RGB_CMD_BUF_MIN   32u
#define G5_RGB_SYNC_BUF_MIN  96u
#define G5_RGB_TEXT_BUF_MIN  128u
#define G5_RGB_HEX_BUF_MIN   8u
#define G5_RGB_LABEL_BUF_MIN 20u

typedef enum {
    G5_RGB_THEME_GHOST = 0,         /* Default */
    G5_RGB_THEME_TACTICAL = 1,
    G5_RGB_THEME_CYBER = 2,
    G5_RGB_THEME_PULSE = 3,
    G5_RGB_THEME_STEALTH = 4,       /* Zero emission on both BW16 and Flipper LEDs */
    G5_RGB_THEME_CUSTOM_BREATH = 5, /* User-defined custom color organic breath */
    G5_RGB_THEME_CUSTOM_SOLID = 6,  /* User-defined custom color silk-steady glow */
    G5_RGB_THEME_COUNT = 7
} G5RgbTheme;

typedef enum {
    G5_RGB_BRI_10 = 0,
    G5_RGB_BRI_25 = 1,
    G5_RGB_BRI_50 = 2, /* Default */
    G5_RGB_BRI_75 = 3,
    G5_RGB_BRI_100 = 4,
    G5_RGB_BRI_COUNT = 5
} G5RgbBright;

typedef enum {
    G5_RGB_REACTIVE_CALM = 0,   /* Quiet: no overlays, no telemetry blips */
    G5_RGB_REACTIVE_ON = 1,     /* Default: overlays + live RF telemetry blips */
    G5_RGB_REACTIVE_ALERTS = 2, /* Overlays only, no high-frequency scan/TX blips */
    G5_RGB_REACTIVE_COUNT = 3
} G5RgbReactive;

typedef enum {
    G5_RGB_FLIPPER_LED_SYNC = 0, /* Default */
    G5_RGB_FLIPPER_LED_BW16_ONLY = 1,
    G5_RGB_FLIPPER_LED_COUNT = 2
} G5RgbFlipperLed;

typedef enum {
    G5_RGB_FX_AMBIENT = 0,   /* Keep idle theme/custom color during actions; alerts still fire */
    G5_RGB_FX_SIGNATURE = 1, /* Uniform theme/custom hue, distinct optical waveforms */
    G5_RGB_FX_SEMANTIC = 2,  /* Default: full 22-state semantic palette + waveforms */
    G5_RGB_FX_COUNT = 3
} G5RgbActionFx;

typedef enum {
    G5_RGB_SLOT_IDLE = 0,   /* Idle / Custom Breath & Solid / Signature hue (#00DCFF) */
    G5_RGB_SLOT_SCAN = 1,   /* Optional manual override for Scan states (default AUTO) */
    G5_RGB_SLOT_ATTACK = 2, /* Optional manual override for Attack/TX states (default AUTO) */
    G5_RGB_SLOT_COUNT = 3
} G5RgbColorSlot;

typedef enum {
    G5_RGB_SHOW_OFF = 0,
    G5_RGB_SHOW_IDLE = 1,
    G5_RGB_SHOW_SCAN_2G = 2,
    G5_RGB_SHOW_SCAN_5G = 3,
    G5_RGB_SHOW_DEAUTH_MULTI = 4,
    G5_RGB_SHOW_BEACON_SPAM = 5,
    G5_RGB_SHOW_EVIL_PORTAL = 6,
    G5_RGB_SHOW_EAPOL_WIN = 7,
    G5_RGB_SHOW_BADBLE_TYPE = 8,
    G5_RGB_SHOW_AUTO_TOUR = 9,
    G5_RGB_SHOW_COUNT = 10
} G5RgbShowId;

typedef struct {
    uint8_t r;
    uint8_t g;
    uint8_t b;
} G5RgbColor;

typedef struct {
    const char* name;
    G5RgbColor rgb;
} G5RgbPreset;

typedef struct {
    uint8_t theme;       /* G5RgbTheme (0..6) */
    uint8_t bright;      /* G5RgbBright (0..4) */
    uint8_t reactive;    /* G5RgbReactive (0=Calm, 1=On, 2=Alerts Only) */
    uint8_t flipper_led; /* G5RgbFlipperLed (0=Sync, 1=BW16 Only) */
    uint8_t action_fx;   /* G5RgbActionFx (0=Ambient, 1=Signature, 2=Pro Semantic) */
    bool slot_auto[G5_RGB_SLOT_COUNT];
    G5RgbColor slot_color[G5_RGB_SLOT_COUNT];
} G5RgbUserConfig;

/* Returns default custom color: Ice Cyan (#00DCFF). */
G5RgbColor g5_rgb_default_custom_color(void);

/* Returns true iff both RGB triples match exactly. */
bool g5_rgb_color_equals(G5RgbColor a, G5RgbColor b);

/*
 * Returns default config:
 *   Ghost(0), 50%(2), Reactive=On(1), Flipper=Sync(0), ActionFX=Pro Semantic(2),
 *   slot 0 (Idle)=#00DCFF (slot_auto=false), slot 1 (Scan)=AUTO, slot 2 (Attack)=AUTO.
 */
G5RgbUserConfig g5_rgb_default_user_config(void);

/* Returns true iff cfg is non-NULL and all enum fields are within range. */
bool g5_rgb_user_config_is_valid(const G5RgbUserConfig* cfg);

/* Stable UI display labels for VariableItemList; out-of-range returns "?". */
const char* g5_rgb_theme_label(uint8_t theme);
const char* g5_rgb_bright_label(uint8_t bright);
const char* g5_rgb_reactive_label(uint8_t reactive);
const char* g5_rgb_flipper_led_label(uint8_t flipper_led);
const char* g5_rgb_action_fx_label(uint8_t action_fx);
const char* g5_rgb_slot_label(uint8_t slot);
const char* g5_rgb_show_label(uint8_t show_id);

/*
 * 16 hardware-calibrated preset palette accessors (stored in Flash .rodata).
 * g5_rgb_preset_get returns NULL when index >= G5_RGB_PRESET_COUNT.
 * g5_rgb_preset_label returns "?" when index >= G5_RGB_PRESET_COUNT.
 * g5_rgb_preset_find returns matching index (0..15) or -1 if not a preset.
 */
const G5RgbPreset* g5_rgb_preset_get(uint8_t index);
const char* g5_rgb_preset_label(uint8_t index);
int g5_rgb_preset_find(G5RgbColor color);

/*
 * Strict hex color codec (hand-written, never sscanf).
 * g5_rgb_parse_hex_color accepts "RRGGBB" or "#RRGGBB" (case-insensitive,
 * no leading/trailing whitespace, no 0x prefix). Leaves *out unmodified on failure.
 * g5_rgb_format_hex_color writes uppercase "#RRGGBB" (needs >=8B) when with_hash
 * is true, or "RRGGBB" (needs >=7B) when false. Never writes past out_sz.
 */
bool g5_rgb_parse_hex_color(const char* text, G5RgbColor* out);
bool g5_rgb_format_hex_color(G5RgbColor color, bool with_hash, char* out, size_t out_sz);

/*
 * Format human-readable UI value label for a color slot:
 *   - "AUTO" when cfg->slot_auto[slot] is true
 *   - Preset name (e.g. "Ice Cyan") when matching one of the 16 presets
 *   - Uppercase "#RRGGBB" otherwise
 * Never writes past out_sz; sets out[0] = '\0' on failure when out != NULL && out_sz > 0.
 */
bool g5_rgb_format_slot_label(
    const G5RgbUserConfig* cfg,
    uint8_t slot,
    char* out,
    size_t out_sz);

/*
 * Serialize cfg into key=value text:
 *   theme=<0..6>\nbright=<0..4>\nreactive=<0..2>\nflipper_led=<0..1>\n
 *   action_fx=<0..2>\ncol_idle=<AUTO|RRGGBB>\ncol_scan=<AUTO|RRGGBB>\n
 *   col_attack=<AUTO|RRGGBB>\n
 * On success writes NUL-terminated text to out, stores byte count (excluding NUL)
 * in *out_len when non-NULL, and returns true.
 * On invalid cfg, NULL out, or insufficient out_sz returns false without ever
 * writing past out_sz (when out != NULL && out_sz > 0, sets out[0] = '\0';
 * when out_len != NULL, sets *out_len = 0).
 */
bool g5_rgb_config_serialize(
    const G5RgbUserConfig* cfg,
    char* out,
    size_t out_sz,
    size_t* out_len);

/*
 * Deserialize key=value text into *out using strtol & strict hex (never sscanf).
 * Always initializes *out to defaults first (when out != NULL), so missing or
 * invalid fields safely fall back to defaults and *out is always valid on return.
 * Supports \r\n and \n, blank lines, leading/trailing spaces/tabs around lines,
 * keys, and values, and ignores unknown keys for forward compatibility.
 *
 * Backward compatibility:
 *   - Legacy 4-key files (theme, bright, reactive, flipper_led) are accepted
 *     losslessly and return true with Pro extension fields populated to defaults.
 *   - Pro extension keys (action_fx, col_idle, col_scan, col_attack) are optional
 *     when absent, but if present must be valid (malformed values fall back to
 *     default and mark an error so deserialize returns false).
 *   - Color values accept AUTO (case-insensitive), RRGGBB, or #RRGGBB.
 *
 * Returns true iff out != NULL, text != NULL, all four core keys are present,
 * and no malformed line or out-of-range/invalid value was encountered.
 */
bool g5_rgb_config_deserialize(const char* text, G5RgbUserConfig* out);

/*
 * Format BW16 UART command "RGB <theme> <bright> <react>\n" into out.
 * Validates cfg pointer, all enum bounds, out pointer, and out_sz capacity.
 * Returns false on failure without writing past out_sz (sets out[0] = '\0'
 * when out != NULL && out_sz > 0).
 */
bool g5_rgb_format_cmd(const G5RgbUserConfig* cfg, char* out, size_t out_sz);

/*
 * Capability-aware "RGB <theme> <bright> <react>\n" formatter.
 * When pro_cap is true, behaves identically to g5_rgb_format_cmd.
 * When pro_cap is false (legacy BW16 firmware advertising 'R' without 'P'),
 * gracefully downgrades Pro-only values:
 *   - theme Custom Breath(5) / Custom Solid(6) -> Ghost(0)
 *   - reactive Alerts Only(2) -> On(1)
 */
bool g5_rgb_format_cmd_compat(
    const G5RgbUserConfig* cfg,
    bool pro_cap,
    char* out,
    size_t out_sz);

/* Format "RGBFX <action_fx 0..2>\n". */
bool g5_rgb_format_fx_cmd(uint8_t action_fx, char* out, size_t out_sz);

/* Format "RGBCOL <slot 0..2> <AUTO|RRGGBB>\n" (no '#' prefix, matches BW16 parser). */
bool g5_rgb_format_col_cmd(
    uint8_t slot,
    bool use_auto,
    G5RgbColor color,
    char* out,
    size_t out_sz);

/* Format "RGBCOL <slot> <AUTO|RRGGBB>\n" directly from cfg->slot_auto/slot_color. */
bool g5_rgb_format_slot_cmd(
    const G5RgbUserConfig* cfg,
    uint8_t slot,
    char* out,
    size_t out_sz);

/* Format "RGBSHOW <show_id 0..9>\n". */
bool g5_rgb_format_show_cmd(uint8_t show_id, char* out, size_t out_sz);

/*
 * Format full multi-command startup/sync bundle into out:
 *   - When pro_cap is true (5 newline-terminated commands, slots/FX committed before RGB):
 *       RGBCOL 0 <AUTO|RRGGBB>\n
 *       RGBCOL 1 <AUTO|RRGGBB>\n
 *       RGBCOL 2 <AUTO|RRGGBB>\n
 *       RGBFX <action_fx>\n
 *       RGB <theme> <bright> <reactive>\n
 *   - When pro_cap is false (legacy 'R'-only firmware):
 *       RGB <compat_theme> <bright> <compat_reactive>\n
 * Stores byte count (excluding NUL) in *out_len when non-NULL.
 * Never writes past out_sz; sets out[0] = '\0' and *out_len = 0 on failure.
 */
bool g5_rgb_format_sync_cmds(
    const G5RgbUserConfig* cfg,
    bool pro_cap,
    char* out,
    size_t out_sz,
    size_t* out_len);

/* Returns true iff caps is non-NULL and contains 'R' (base RGB capability). */
bool g5_rgb_fw_has_cap(const char* caps);

/* Returns true iff caps is non-NULL and contains 'P' (RGB Pro capability). */
bool g5_rgb_fw_has_pro_cap(const char* caps);

/*
 * Pure Flipper LED gate.
 * Returns true ONLY when cfg is valid, theme != Stealth, and flipper_led == Sync.
 * Returns false for NULL, invalid enum values, Stealth, or BW16 Only.
 * Vibration notifications are independent and are NOT gated by this function.
 */
bool g5_rgb_flipper_led_allowed(const G5RgbUserConfig* cfg);

/*
 * Flipper Zero onboard RGB LED semantic states (1:1 aligned with BW16 RGB Pro
 * 22-state matrix, Custom 3-slot overrides, Action FX, Tactical low-glare cap,
 * and Brightness tier scaling).
 */
typedef enum {
    G5_FLED_OFF = 0,
    G5_FLED_IDLE,
    /* Scan family (honors slot 1 Scan custom color when Pro Semantic) */
    G5_FLED_SCAN_WIFI,
    G5_FLED_SCAN_5G,
    G5_FLED_SCAN_STA,
    G5_FLED_SCAN_BLE,
    G5_FLED_SCAN_GATT,
    /* Attack / TX family (honors slot 2 Attack custom color when Pro Semantic) */
    G5_FLED_ATTACK_DEAUTH,
    G5_FLED_ATTACK_DEAUTH_MULTI,
    G5_FLED_ATTACK_BEACON,
    G5_FLED_ATTACK_BEACON_SPAM,
    G5_FLED_ATTACK_BLE_ADV,
    /* Capture / Lure family */
    G5_FLED_CAPTURE_HS,
    G5_FLED_CAPTURE_PMKID,
    G5_FLED_EVIL_PORTAL,
    /* BLE toolkit family */
    G5_FLED_BLE_IBEACON,
    G5_FLED_BLE_BADBLE_WAIT,
    G5_FLED_BLE_BADBLE_TYPE,
    G5_FLED_COUNT
} G5FlipperLedState;

/*
 * Flipper Zero onboard RGB LED transient alert / capture overlays
 * (gated by g5_rgb_flipper_led_allowed AND reactive != Calm).
 */
typedef enum {
    G5_FLED_EVT_EAPOL_HIT = 0,
    G5_FLED_EVT_HS_COMPLETE,
    G5_FLED_EVT_PMKID_WIN,
    G5_FLED_EVT_EVIL_CRED,
    G5_FLED_EVT_BLE_FLIPPER,
    G5_FLED_EVT_BLE_TRACKER,
    G5_FLED_EVT_SAVE_OK,
    G5_FLED_EVT_SAVE_ERR,
    G5_FLED_EVT_COUNT
} G5FlipperLedEvent;

/*
 * Resolve final 8-bit RGB output for Flipper onboard LED given user config,
 * semantic state, and optional sub-stage (Handshake EAPOL count 0..4 or PMKID
 * stage 0..3: sync/auth/assoc/waitm1).
 *
 * Returns false and sets *out = {0,0,0} when cfg is invalid/NULL, Flipper LED
 * is disallowed (Stealth / BW16 Only), state is OFF/out-of-range, or resolved
 * color is pure black (#000000). Never emits non-zero channels under Stealth.
 */
bool g5_rgb_flipper_resolve_state(
    const G5RgbUserConfig* cfg,
    G5FlipperLedState state,
    uint8_t sub_stage,
    G5RgbColor* out);

/*
 * Resolve final 8-bit RGB output for a transient Flipper LED event flash.
 * Returns false and sets *out = {0,0,0} when Flipper LED is disallowed,
 * reactive == Calm, evt is out of range, or out is NULL.
 */
bool g5_rgb_flipper_resolve_event(
    const G5RgbUserConfig* cfg,
    G5FlipperLedEvent evt,
    G5RgbColor* out);

/* Map Live Showcase show_id (G5RgbShowId 0..9) to synchronized Flipper LED state. */
G5FlipperLedState g5_rgb_flipper_state_for_show(uint8_t show_id);

/* Map Custom Color slot (G5RgbColorSlot 0..2) to live-preview Flipper LED state. */
G5FlipperLedState g5_rgb_flipper_state_for_slot(uint8_t slot);

/*
 * Resolve direct preview color for Custom Colors slot editing (slots 0..2).
 * Always honors the edited slot color (or semantic default when Scan/Attack is
 * AUTO) regardless of current Theme/ActionFX, while strictly enforcing
 * g5_rgb_flipper_led_allowed (Stealth / BW16 Only always return false + {0,0,0}).
 */
bool g5_rgb_flipper_resolve_slot_preview(
    const G5RgbUserConfig* cfg,
    uint8_t slot,
    G5RgbColor* out);

/*
 * Pure-C11 ring-slot & pulse-throttle scheduler for Flipper NotificationSrv LED
 * sequences (zero heap, uint32_t tick wrap-around safe). Ensures no slot is ever
 * overwritten before its NotificationSrv safety window elapses.
 */
#define G5_FLED_RING_SLOTS 16u

typedef struct {
    uint32_t safe_after_tick[G5_FLED_RING_SLOTS];
    bool in_use[G5_FLED_RING_SLOTS];
    uint8_t ring_idx;
    uint32_t queue_tail_tick;
    uint32_t last_pulse_tick;
    bool pulse_seen;
} G5FledPoolState;

void g5_fled_pool_init(G5FledPoolState* pool, uint32_t now_tick);

/* Scale an arbitrary thermal/live RGB color through Flipper brightness tier,
 * Tactical low-glare cap, Stealth/BW16-only gating, and Ambient FX override. */
bool g5_rgb_flipper_scale_raw(
    const G5RgbUserConfig* cfg,
    G5RgbColor raw,
    G5RgbColor* out);

void g5_fled_pool_note_delay(G5FledPoolState* pool, uint32_t now_tick, uint32_t dur_ticks);

bool g5_fled_pool_acquire(
    G5FledPoolState* pool,
    uint32_t now_tick,
    bool pulse,
    bool high_prio,
    uint32_t pulse_min_gap_ticks,
    uint32_t seq_dur_ticks,
    uint32_t guard_ticks,
    uint8_t* out_slot);

#ifdef __cplusplus
}
#endif

#endif /* G5_RGB_CONFIG_H */
