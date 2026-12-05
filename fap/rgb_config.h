/*
 * 5Ghost WiFi Lab — FAP RGB configuration, serialization, UART command
 * formatting, capability detection, and Flipper LED gating.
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

/* IDENT caps= character advertising BW16 RGB protocol support. */
#define G5_RGB_CAP_CHAR 'R'

/* Recommended minimum caller buffer sizes (including trailing NUL). */
#define G5_RGB_CMD_BUF_MIN  16u
#define G5_RGB_TEXT_BUF_MIN 64u

typedef enum {
    G5_RGB_THEME_GHOST = 0,    /* Default */
    G5_RGB_THEME_TACTICAL = 1,
    G5_RGB_THEME_CYBER = 2,
    G5_RGB_THEME_PULSE = 3,
    G5_RGB_THEME_STEALTH = 4,  /* Zero emission on both BW16 and Flipper LEDs */
    G5_RGB_THEME_COUNT = 5
} G5RgbTheme;

typedef enum {
    G5_RGB_BRI_10 = 0,
    G5_RGB_BRI_25 = 1,
    G5_RGB_BRI_50 = 2,  /* Default */
    G5_RGB_BRI_75 = 3,
    G5_RGB_BRI_100 = 4,
    G5_RGB_BRI_COUNT = 5
} G5RgbBright;

typedef enum {
    G5_RGB_REACTIVE_CALM = 0,
    G5_RGB_REACTIVE_ON = 1,  /* Default */
    G5_RGB_REACTIVE_COUNT = 2
} G5RgbReactive;

typedef enum {
    G5_RGB_FLIPPER_LED_SYNC = 0,       /* Default */
    G5_RGB_FLIPPER_LED_BW16_ONLY = 1,
    G5_RGB_FLIPPER_LED_COUNT = 2
} G5RgbFlipperLed;

typedef struct {
    uint8_t theme;       /* G5RgbTheme (0..4) */
    uint8_t bright;      /* G5RgbBright (0..4) */
    uint8_t reactive;    /* G5RgbReactive (0=Calm, 1=On) */
    uint8_t flipper_led; /* G5RgbFlipperLed (0=Sync, 1=BW16 Only) */
} G5RgbUserConfig;

/* Returns default config: Ghost(0), 50%(2), Reactive=On(1), Flipper=Sync(0). */
G5RgbUserConfig g5_rgb_default_user_config(void);

/* Returns true iff cfg is non-NULL and all enum fields are within range. */
bool g5_rgb_user_config_is_valid(const G5RgbUserConfig* cfg);

/* Stable UI display labels for VariableItemList; out-of-range returns "?". */
const char* g5_rgb_theme_label(uint8_t theme);
const char* g5_rgb_bright_label(uint8_t bright);
const char* g5_rgb_reactive_label(uint8_t reactive);
const char* g5_rgb_flipper_led_label(uint8_t flipper_led);

/*
 * Serialize cfg into key=value text:
 *   theme=<0..4>\nbright=<0..4>\nreactive=<0..1>\nflipper_led=<0..1>\n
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
 * Deserialize key=value text into *out using strtol (never sscanf).
 * Always initializes *out to defaults first (when out != NULL), so missing or
 * invalid fields safely fall back to defaults and *out is always valid on return.
 * Supports \r\n and \n, blank lines, leading/trailing spaces/tabs around lines,
 * keys, and values, and ignores unknown keys for forward compatibility.
 * Returns true iff out != NULL, text != NULL, all four known keys are present,
 * and no malformed line or out-of-range/non-numeric value was encountered.
 */
bool g5_rgb_config_deserialize(const char* text, G5RgbUserConfig* out);

/*
 * Format BW16 UART command "RGB <theme> <bright> <react>\n" into out.
 * Validates cfg pointer, all enum bounds, out pointer, and out_sz capacity.
 * Returns false on failure without writing past out_sz (sets out[0] = '\0'
 * when out != NULL && out_sz > 0).
 */
bool g5_rgb_format_cmd(const G5RgbUserConfig* cfg, char* out, size_t out_sz);

/* Returns true iff caps is non-NULL and contains the 'R' capability flag. */
bool g5_rgb_fw_has_cap(const char* caps);

/*
 * Pure Flipper LED gate.
 * Returns true ONLY when cfg is valid, theme != Stealth, and flipper_led == Sync.
 * Returns false for NULL, invalid enum values, Stealth, or BW16 Only.
 * Vibration notifications are independent and are NOT gated by this function.
 */
bool g5_rgb_flipper_led_allowed(const G5RgbUserConfig* cfg);

#ifdef __cplusplus
}
#endif

#endif /* G5_RGB_CONFIG_H */
