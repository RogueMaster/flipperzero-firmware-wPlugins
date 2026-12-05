/*
 * 5Ghost WiFi Lab — FAP RGB Pro configuration, 16-preset palette, #RRGGBB
 * codec, key=value persistence, UART command formatting, capability detection,
 * and Flipper LED gating.
 *
 * Pure C11, zero Flipper SDK dependencies, small stack footprint for FAP stack.
 * Never uses sscanf.
 *
 * Copyright (c) 2026 PINGEQUA. Clean-room original.
 */
#include "rgb_config.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define G5_RGB_KEY_THEME       (1u << 0)
#define G5_RGB_KEY_BRIGHT      (1u << 1)
#define G5_RGB_KEY_REACTIVE    (1u << 2)
#define G5_RGB_KEY_FLIPPER_LED (1u << 3)
#define G5_RGB_KEY_CORE_ALL \
    (G5_RGB_KEY_THEME | G5_RGB_KEY_BRIGHT | G5_RGB_KEY_REACTIVE | G5_RGB_KEY_FLIPPER_LED)

static const char kHexDigits[16] = {
    '0', '1', '2', '3', '4', '5', '6', '7',
    '8', '9', 'A', 'B', 'C', 'D', 'E', 'F',
};

static const char* const kThemeLabels[G5_RGB_THEME_COUNT] = {
    "Ghost",
    "Tactical",
    "Cyber",
    "Pulse",
    "Stealth",
    "Custom Breath",
    "Custom Solid",
};

static const char* const kBrightLabels[G5_RGB_BRI_COUNT] = {
    "10%",
    "25%",
    "50%",
    "75%",
    "100%",
};

static const char* const kReactiveLabels[G5_RGB_REACTIVE_COUNT] = {
    "Calm",
    "On",
    "Alerts Only",
};

static const char* const kFlipperLedLabels[G5_RGB_FLIPPER_LED_COUNT] = {
    "Sync",
    "BW16 Only",
};

static const char* const kActionFxLabels[G5_RGB_FX_COUNT] = {
    "Ambient",
    "Signature",
    "Pro Semantic",
};

static const char* const kSlotLabels[G5_RGB_SLOT_COUNT] = {
    "Idle/Custom",
    "Scan",
    "Attack",
};

static const char* const kShowLabels[G5_RGB_SHOW_COUNT] = {
    "Off",
    "Idle",
    "Scan 2.4G",
    "Scan 5G",
    "Deauth Multi",
    "Beacon Spam",
    "Evil Portal",
    "EAPOL Win",
    "BadBLE Type",
    "Auto Tour",
};

/*
 * 16 hardware-calibrated presets in Flash (.rodata) with unique RGB triples.
 * Index 0 matches g5_rgb_default_custom_color() (#00DCFF).
 */
static const G5RgbPreset kPresets[G5_RGB_PRESET_COUNT] = {
    {"Ice Cyan", {0x00u, 0xDCu, 0xFFu}},
    {"Ghost Aqua", {0x00u, 0xFFu, 0xB4u}},
    {"Emerald", {0x00u, 0xE6u, 0x5Au}},
    {"Lime Pulse", {0x8Cu, 0xFFu, 0x1Eu}},
    {"Solar Gold", {0xFFu, 0xC8u, 0x00u}},
    {"Amber Tac", {0xFFu, 0x78u, 0x00u}},
    {"Flipper Org", {0xFFu, 0x4Eu, 0x00u}},
    {"Crimson", {0xFFu, 0x14u, 0x28u}},
    {"Hot Rose", {0xFFu, 0x1Eu, 0x78u}},
    {"Magenta", {0xFFu, 0x00u, 0xDCu}},
    {"Phantom Vio", {0x8Au, 0x2Bu, 0xFFu}},
    {"Deep Indigo", {0x3Cu, 0x32u, 0xFFu}},
    {"Electric Blu", {0x00u, 0x6Eu, 0xFFu}},
    {"Sky Frost", {0x50u, 0xC8u, 0xFFu}},
    {"Pure White", {0xFFu, 0xFFu, 0xFFu}},
    {"Warm White", {0xFFu, 0xD2u, 0x8Cu}},
};

static bool is_hspace(char c) {
    return c == ' ' || c == '\t';
}

static char to_upper_ascii(char c) {
    return (c >= 'a' && c <= 'z') ? (char)(c - ('a' - 'A')) : c;
}

static int hex_nibble(char c) {
    if(c >= '0' && c <= '9') {
        return (int)(c - '0');
    }
    if(c >= 'a' && c <= 'f') {
        return 10 + (int)(c - 'a');
    }
    if(c >= 'A' && c <= 'F') {
        return 10 + (int)(c - 'A');
    }
    return -1;
}

static bool slice_equals(const char* start, const char* end, const char* literal) {
    const size_t len = (size_t)(end - start);
    const size_t lit_len = strlen(literal);
    return len == lit_len && memcmp(start, literal, len) == 0;
}

static bool slice_equals_auto(const char* start, const char* end) {
    if(start == NULL || end == NULL || (size_t)(end - start) != 4u) {
        return false;
    }
    return to_upper_ascii(start[0]) == 'A' && to_upper_ascii(start[1]) == 'U' &&
           to_upper_ascii(start[2]) == 'T' && to_upper_ascii(start[3]) == 'O';
}

static bool parse_u8_in_range(
    const char* start,
    const char* end,
    uint8_t max_exclusive,
    uint8_t* out_val) {
    if(start == NULL || end == NULL || out_val == NULL || start >= end) {
        return false;
    }
    /* Base-10 unsigned ASCII digits only: reject signs (+/-), spaces, hex, or control chars. */
    for(const char* c = start; c < end; c++) {
        if(*c < '0' || *c > '9') {
            return false;
        }
    }

    errno = 0;
    char* endptr = NULL;
    const long val = strtol(start, &endptr, 10);
    if(errno != 0 || endptr != end) {
        errno = 0;
        return false;
    }
    if(val < 0 || val >= (long)max_exclusive) {
        return false;
    }

    *out_val = (uint8_t)val;
    return true;
}

static bool parse_hex_slice(const char* start, const char* end, G5RgbColor* out) {
    if(start == NULL || end == NULL || out == NULL || start >= end) {
        return false;
    }
    size_t len = (size_t)(end - start);
    if(len == 7u) {
        if(start[0] != '#') {
            return false;
        }
        start++;
        len = 6u;
    }
    if(len != 6u) {
        return false;
    }

    int nib[6];
    for(size_t i = 0; i < 6u; i++) {
        nib[i] = hex_nibble(start[i]);
        if(nib[i] < 0) {
            return false;
        }
    }

    out->r = (uint8_t)((nib[0] << 4) | nib[1]);
    out->g = (uint8_t)((nib[2] << 4) | nib[3]);
    out->b = (uint8_t)((nib[4] << 4) | nib[5]);
    return true;
}

static bool parse_slot_slice(
    const char* start,
    const char* end,
    bool* out_auto,
    G5RgbColor* out_color) {
    if(start == NULL || end == NULL || out_auto == NULL || out_color == NULL || start >= end) {
        return false;
    }
    if(slice_equals_auto(start, end)) {
        *out_auto = true;
        *out_color = g5_rgb_default_custom_color();
        return true;
    }
    G5RgbColor rgb;
    if(!parse_hex_slice(start, end, &rgb)) {
        return false;
    }
    *out_auto = false;
    *out_color = rgb;
    return true;
}

static bool format_slot_token(bool use_auto, G5RgbColor color, char out[8]) {
    if(use_auto) {
        memcpy(out, "AUTO", 5u);
        return true;
    }
    return g5_rgb_format_hex_color(color, false, out, 8u);
}

static bool copy_checked(const char* src, size_t src_len, char* out, size_t out_sz) {
    if(out == NULL || out_sz == 0 || src_len >= out_sz) {
        return false;
    }
    memcpy(out, src, src_len);
    out[src_len] = '\0';
    return true;
}

G5RgbColor g5_rgb_default_custom_color(void) {
    G5RgbColor c;
    c.r = G5_RGB_DEFAULT_CUSTOM_R;
    c.g = G5_RGB_DEFAULT_CUSTOM_G;
    c.b = G5_RGB_DEFAULT_CUSTOM_B;
    return c;
}

bool g5_rgb_color_equals(G5RgbColor a, G5RgbColor b) {
    return a.r == b.r && a.g == b.g && a.b == b.b;
}

G5RgbUserConfig g5_rgb_default_user_config(void) {
    G5RgbUserConfig cfg;
    const G5RgbColor def_col = g5_rgb_default_custom_color();
    cfg.theme = (uint8_t)G5_RGB_THEME_GHOST;
    cfg.bright = (uint8_t)G5_RGB_BRI_50;
    cfg.reactive = (uint8_t)G5_RGB_REACTIVE_ON;
    cfg.flipper_led = (uint8_t)G5_RGB_FLIPPER_LED_SYNC;
    cfg.action_fx = (uint8_t)G5_RGB_FX_SEMANTIC;
    cfg.slot_auto[G5_RGB_SLOT_IDLE] = false;
    cfg.slot_auto[G5_RGB_SLOT_SCAN] = true;
    cfg.slot_auto[G5_RGB_SLOT_ATTACK] = true;
    for(uint8_t i = 0; i < (uint8_t)G5_RGB_SLOT_COUNT; i++) {
        cfg.slot_color[i] = def_col;
    }
    return cfg;
}

bool g5_rgb_user_config_is_valid(const G5RgbUserConfig* cfg) {
    if(cfg == NULL) {
        return false;
    }
    return cfg->theme < (uint8_t)G5_RGB_THEME_COUNT &&
           cfg->bright < (uint8_t)G5_RGB_BRI_COUNT &&
           cfg->reactive < (uint8_t)G5_RGB_REACTIVE_COUNT &&
           cfg->flipper_led < (uint8_t)G5_RGB_FLIPPER_LED_COUNT &&
           cfg->action_fx < (uint8_t)G5_RGB_FX_COUNT;
}

const char* g5_rgb_theme_label(uint8_t theme) {
    if(theme >= (uint8_t)G5_RGB_THEME_COUNT) {
        return "?";
    }
    return kThemeLabels[theme];
}

const char* g5_rgb_bright_label(uint8_t bright) {
    if(bright >= (uint8_t)G5_RGB_BRI_COUNT) {
        return "?";
    }
    return kBrightLabels[bright];
}

const char* g5_rgb_reactive_label(uint8_t reactive) {
    if(reactive >= (uint8_t)G5_RGB_REACTIVE_COUNT) {
        return "?";
    }
    return kReactiveLabels[reactive];
}

const char* g5_rgb_flipper_led_label(uint8_t flipper_led) {
    if(flipper_led >= (uint8_t)G5_RGB_FLIPPER_LED_COUNT) {
        return "?";
    }
    return kFlipperLedLabels[flipper_led];
}

const char* g5_rgb_action_fx_label(uint8_t action_fx) {
    if(action_fx >= (uint8_t)G5_RGB_FX_COUNT) {
        return "?";
    }
    return kActionFxLabels[action_fx];
}

const char* g5_rgb_slot_label(uint8_t slot) {
    if(slot >= (uint8_t)G5_RGB_SLOT_COUNT) {
        return "?";
    }
    return kSlotLabels[slot];
}

const char* g5_rgb_show_label(uint8_t show_id) {
    if(show_id >= (uint8_t)G5_RGB_SHOW_COUNT) {
        return "?";
    }
    return kShowLabels[show_id];
}

const G5RgbPreset* g5_rgb_preset_get(uint8_t index) {
    if(index >= (uint8_t)G5_RGB_PRESET_COUNT) {
        return NULL;
    }
    return &kPresets[index];
}

const char* g5_rgb_preset_label(uint8_t index) {
    if(index >= (uint8_t)G5_RGB_PRESET_COUNT) {
        return "?";
    }
    return kPresets[index].name;
}

int g5_rgb_preset_find(G5RgbColor color) {
    for(size_t i = 0; i < (size_t)G5_RGB_PRESET_COUNT; i++) {
        if(g5_rgb_color_equals(kPresets[i].rgb, color)) {
            return (int)i;
        }
    }
    return -1;
}

bool g5_rgb_parse_hex_color(const char* text, G5RgbColor* out) {
    if(text == NULL || out == NULL) {
        return false;
    }
    /* Bounded scan: valid hex is 6 ("RRGGBB") or 7 ("#RRGGBB") bytes. */
    size_t len = 0;
    while(len < 8u && text[len] != '\0') {
        len++;
    }
    if(len != 6u && len != 7u) {
        return false;
    }
    return parse_hex_slice(text, text + len, out);
}

bool g5_rgb_format_hex_color(G5RgbColor color, bool with_hash, char* out, size_t out_sz) {
    const size_t needed = with_hash ? 8u : 7u;
    if(out != NULL && out_sz > 0) {
        out[0] = '\0';
    }
    if(out == NULL || out_sz < needed) {
        return false;
    }

    size_t pos = 0;
    if(with_hash) {
        out[pos++] = '#';
    }
    out[pos++] = kHexDigits[(color.r >> 4) & 0x0Fu];
    out[pos++] = kHexDigits[color.r & 0x0Fu];
    out[pos++] = kHexDigits[(color.g >> 4) & 0x0Fu];
    out[pos++] = kHexDigits[color.g & 0x0Fu];
    out[pos++] = kHexDigits[(color.b >> 4) & 0x0Fu];
    out[pos++] = kHexDigits[color.b & 0x0Fu];
    out[pos] = '\0';
    return true;
}

bool g5_rgb_format_slot_label(
    const G5RgbUserConfig* cfg,
    uint8_t slot,
    char* out,
    size_t out_sz) {
    if(out != NULL && out_sz > 0) {
        out[0] = '\0';
    }
    if(!g5_rgb_user_config_is_valid(cfg) || slot >= (uint8_t)G5_RGB_SLOT_COUNT || out == NULL ||
       out_sz == 0) {
        return false;
    }

    if(cfg->slot_auto[slot]) {
        return copy_checked("AUTO", 4u, out, out_sz);
    }
    const int preset_idx = g5_rgb_preset_find(cfg->slot_color[slot]);
    if(preset_idx >= 0) {
        const char* name = kPresets[preset_idx].name;
        return copy_checked(name, strlen(name), out, out_sz);
    }
    return g5_rgb_format_hex_color(cfg->slot_color[slot], true, out, out_sz);
}

bool g5_rgb_config_serialize(
    const G5RgbUserConfig* cfg,
    char* out,
    size_t out_sz,
    size_t* out_len) {
    char tmp[G5_RGB_TEXT_BUF_MIN];
    char tok_idle[8];
    char tok_scan[8];
    char tok_attack[8];
    int n;

    if(out_len != NULL) {
        *out_len = 0;
    }
    if(out != NULL && out_sz > 0) {
        out[0] = '\0';
    }
    if(!g5_rgb_user_config_is_valid(cfg) || out == NULL || out_sz == 0) {
        return false;
    }

    if(!format_slot_token(
           cfg->slot_auto[G5_RGB_SLOT_IDLE], cfg->slot_color[G5_RGB_SLOT_IDLE], tok_idle) ||
       !format_slot_token(
           cfg->slot_auto[G5_RGB_SLOT_SCAN], cfg->slot_color[G5_RGB_SLOT_SCAN], tok_scan) ||
       !format_slot_token(
           cfg->slot_auto[G5_RGB_SLOT_ATTACK], cfg->slot_color[G5_RGB_SLOT_ATTACK], tok_attack)) {
        return false;
    }

    n = snprintf(
        tmp,
        sizeof(tmp),
        "theme=%u\nbright=%u\nreactive=%u\nflipper_led=%u\n"
        "action_fx=%u\ncol_idle=%s\ncol_scan=%s\ncol_attack=%s\n",
        (unsigned int)cfg->theme,
        (unsigned int)cfg->bright,
        (unsigned int)cfg->reactive,
        (unsigned int)cfg->flipper_led,
        (unsigned int)cfg->action_fx,
        tok_idle,
        tok_scan,
        tok_attack);
    if(n < 0 || (size_t)n >= sizeof(tmp) || (size_t)n >= out_sz) {
        return false;
    }

    memcpy(out, tmp, (size_t)n + 1u);
    if(out_len != NULL) {
        *out_len = (size_t)n;
    }
    return true;
}

bool g5_rgb_config_deserialize(const char* text, G5RgbUserConfig* out) {
    const G5RgbUserConfig defaults = g5_rgb_default_user_config();
    unsigned int seen_core_mask = 0;
    bool has_error = false;
    const char* cursor;

    if(out == NULL) {
        return false;
    }
    *out = defaults;
    if(text == NULL) {
        return false;
    }

    cursor = text;
    while(*cursor != '\0') {
        const char* line_start = cursor;
        const char* line_end = cursor;
        const char* eq = NULL;
        const char* p;

        while(*line_end != '\0' && *line_end != '\n') {
            line_end++;
        }
        cursor = (*line_end == '\n') ? (line_end + 1) : line_end;

        /* Strip trailing CRs from CRLF lines. */
        while(line_end > line_start && *(line_end - 1) == '\r') {
            line_end--;
        }
        /* Trim outer horizontal whitespace. */
        while(line_start < line_end && is_hspace(*line_start)) {
            line_start++;
        }
        while(line_end > line_start && is_hspace(*(line_end - 1))) {
            line_end--;
        }

        /* Skip blank lines. */
        if(line_start == line_end) {
            continue;
        }

        for(p = line_start; p < line_end; p++) {
            if(*p == '=') {
                eq = p;
                break;
            }
        }
        if(eq == NULL) {
            has_error = true;
            continue;
        }

        const char* key_start = line_start;
        const char* key_end = eq;
        while(key_end > key_start && is_hspace(*(key_end - 1))) {
            key_end--;
        }
        if(key_start == key_end) {
            has_error = true;
            continue;
        }

        const char* val_start = eq + 1;
        const char* val_end = line_end;
        while(val_start < val_end && is_hspace(*val_start)) {
            val_start++;
        }

        uint8_t parsed = 0;
        bool parsed_auto = true;
        G5RgbColor parsed_color;

        if(slice_equals(key_start, key_end, "theme")) {
            if(parse_u8_in_range(val_start, val_end, (uint8_t)G5_RGB_THEME_COUNT, &parsed)) {
                out->theme = parsed;
                seen_core_mask |= G5_RGB_KEY_THEME;
            } else {
                out->theme = defaults.theme;
                seen_core_mask &= ~G5_RGB_KEY_THEME;
                has_error = true;
            }
        } else if(slice_equals(key_start, key_end, "bright")) {
            if(parse_u8_in_range(val_start, val_end, (uint8_t)G5_RGB_BRI_COUNT, &parsed)) {
                out->bright = parsed;
                seen_core_mask |= G5_RGB_KEY_BRIGHT;
            } else {
                out->bright = defaults.bright;
                seen_core_mask &= ~G5_RGB_KEY_BRIGHT;
                has_error = true;
            }
        } else if(slice_equals(key_start, key_end, "reactive")) {
            if(parse_u8_in_range(val_start, val_end, (uint8_t)G5_RGB_REACTIVE_COUNT, &parsed)) {
                out->reactive = parsed;
                seen_core_mask |= G5_RGB_KEY_REACTIVE;
            } else {
                out->reactive = defaults.reactive;
                seen_core_mask &= ~G5_RGB_KEY_REACTIVE;
                has_error = true;
            }
        } else if(slice_equals(key_start, key_end, "flipper_led")) {
            if(parse_u8_in_range(
                   val_start, val_end, (uint8_t)G5_RGB_FLIPPER_LED_COUNT, &parsed)) {
                out->flipper_led = parsed;
                seen_core_mask |= G5_RGB_KEY_FLIPPER_LED;
            } else {
                out->flipper_led = defaults.flipper_led;
                seen_core_mask &= ~G5_RGB_KEY_FLIPPER_LED;
                has_error = true;
            }
        } else if(slice_equals(key_start, key_end, "action_fx")) {
            if(parse_u8_in_range(val_start, val_end, (uint8_t)G5_RGB_FX_COUNT, &parsed)) {
                out->action_fx = parsed;
            } else {
                out->action_fx = defaults.action_fx;
                has_error = true;
            }
        } else if(slice_equals(key_start, key_end, "col_idle")) {
            if(parse_slot_slice(val_start, val_end, &parsed_auto, &parsed_color)) {
                out->slot_auto[G5_RGB_SLOT_IDLE] = parsed_auto;
                out->slot_color[G5_RGB_SLOT_IDLE] = parsed_color;
            } else {
                out->slot_auto[G5_RGB_SLOT_IDLE] = defaults.slot_auto[G5_RGB_SLOT_IDLE];
                out->slot_color[G5_RGB_SLOT_IDLE] = defaults.slot_color[G5_RGB_SLOT_IDLE];
                has_error = true;
            }
        } else if(slice_equals(key_start, key_end, "col_scan")) {
            if(parse_slot_slice(val_start, val_end, &parsed_auto, &parsed_color)) {
                out->slot_auto[G5_RGB_SLOT_SCAN] = parsed_auto;
                out->slot_color[G5_RGB_SLOT_SCAN] = parsed_color;
            } else {
                out->slot_auto[G5_RGB_SLOT_SCAN] = defaults.slot_auto[G5_RGB_SLOT_SCAN];
                out->slot_color[G5_RGB_SLOT_SCAN] = defaults.slot_color[G5_RGB_SLOT_SCAN];
                has_error = true;
            }
        } else if(slice_equals(key_start, key_end, "col_attack")) {
            if(parse_slot_slice(val_start, val_end, &parsed_auto, &parsed_color)) {
                out->slot_auto[G5_RGB_SLOT_ATTACK] = parsed_auto;
                out->slot_color[G5_RGB_SLOT_ATTACK] = parsed_color;
            } else {
                out->slot_auto[G5_RGB_SLOT_ATTACK] = defaults.slot_auto[G5_RGB_SLOT_ATTACK];
                out->slot_color[G5_RGB_SLOT_ATTACK] = defaults.slot_color[G5_RGB_SLOT_ATTACK];
                has_error = true;
            }
        } else {
            /* Unknown key: ignore for forward compatibility. */
            continue;
        }
    }

    return !has_error && (seen_core_mask == G5_RGB_KEY_CORE_ALL);
}

bool g5_rgb_format_cmd_compat(
    const G5RgbUserConfig* cfg,
    bool pro_cap,
    char* out,
    size_t out_sz) {
    char tmp[G5_RGB_CMD_BUF_MIN];
    uint8_t theme;
    uint8_t reactive;
    int n;

    if(out != NULL && out_sz > 0) {
        out[0] = '\0';
    }
    if(!g5_rgb_user_config_is_valid(cfg) || out == NULL || out_sz == 0) {
        return false;
    }

    theme = cfg->theme;
    reactive = cfg->reactive;
    if(!pro_cap) {
        if(theme >= (uint8_t)G5_RGB_THEME_CUSTOM_BREATH) {
            theme = (uint8_t)G5_RGB_THEME_GHOST;
        }
        if(reactive == (uint8_t)G5_RGB_REACTIVE_ALERTS) {
            reactive = (uint8_t)G5_RGB_REACTIVE_ON;
        }
    }

    n = snprintf(
        tmp,
        sizeof(tmp),
        "RGB %u %u %u\n",
        (unsigned int)theme,
        (unsigned int)cfg->bright,
        (unsigned int)reactive);
    if(n < 0 || (size_t)n >= sizeof(tmp) || (size_t)n >= out_sz) {
        return false;
    }

    memcpy(out, tmp, (size_t)n + 1u);
    return true;
}

bool g5_rgb_format_cmd(const G5RgbUserConfig* cfg, char* out, size_t out_sz) {
    return g5_rgb_format_cmd_compat(cfg, true, out, out_sz);
}

bool g5_rgb_format_fx_cmd(uint8_t action_fx, char* out, size_t out_sz) {
    char tmp[G5_RGB_CMD_BUF_MIN];
    int n;

    if(out != NULL && out_sz > 0) {
        out[0] = '\0';
    }
    if(action_fx >= (uint8_t)G5_RGB_FX_COUNT || out == NULL || out_sz == 0) {
        return false;
    }

    n = snprintf(tmp, sizeof(tmp), "RGBFX %u\n", (unsigned int)action_fx);
    if(n < 0 || (size_t)n >= sizeof(tmp) || (size_t)n >= out_sz) {
        return false;
    }

    memcpy(out, tmp, (size_t)n + 1u);
    return true;
}

bool g5_rgb_format_col_cmd(
    uint8_t slot,
    bool use_auto,
    G5RgbColor color,
    char* out,
    size_t out_sz) {
    char tmp[G5_RGB_CMD_BUF_MIN];
    char tok[8];
    int n;

    if(out != NULL && out_sz > 0) {
        out[0] = '\0';
    }
    if(slot >= (uint8_t)G5_RGB_SLOT_COUNT || out == NULL || out_sz == 0) {
        return false;
    }
    if(!format_slot_token(use_auto, color, tok)) {
        return false;
    }

    n = snprintf(tmp, sizeof(tmp), "RGBCOL %u %s\n", (unsigned int)slot, tok);
    if(n < 0 || (size_t)n >= sizeof(tmp) || (size_t)n >= out_sz) {
        return false;
    }

    memcpy(out, tmp, (size_t)n + 1u);
    return true;
}

bool g5_rgb_format_slot_cmd(
    const G5RgbUserConfig* cfg,
    uint8_t slot,
    char* out,
    size_t out_sz) {
    if(out != NULL && out_sz > 0) {
        out[0] = '\0';
    }
    if(!g5_rgb_user_config_is_valid(cfg) || slot >= (uint8_t)G5_RGB_SLOT_COUNT) {
        return false;
    }
    return g5_rgb_format_col_cmd(slot, cfg->slot_auto[slot], cfg->slot_color[slot], out, out_sz);
}

bool g5_rgb_format_show_cmd(uint8_t show_id, char* out, size_t out_sz) {
    char tmp[G5_RGB_CMD_BUF_MIN];
    int n;

    if(out != NULL && out_sz > 0) {
        out[0] = '\0';
    }
    if(show_id >= (uint8_t)G5_RGB_SHOW_COUNT || out == NULL || out_sz == 0) {
        return false;
    }

    n = snprintf(tmp, sizeof(tmp), "RGBSHOW %u\n", (unsigned int)show_id);
    if(n < 0 || (size_t)n >= sizeof(tmp) || (size_t)n >= out_sz) {
        return false;
    }

    memcpy(out, tmp, (size_t)n + 1u);
    return true;
}

bool g5_rgb_format_sync_cmds(
    const G5RgbUserConfig* cfg,
    bool pro_cap,
    char* out,
    size_t out_sz,
    size_t* out_len) {
    char tmp[G5_RGB_SYNC_BUF_MIN];
    size_t total = 0;

    if(out_len != NULL) {
        *out_len = 0;
    }
    if(out != NULL && out_sz > 0) {
        out[0] = '\0';
    }
    if(!g5_rgb_user_config_is_valid(cfg) || out == NULL || out_sz == 0) {
        return false;
    }

    if(!pro_cap) {
        if(!g5_rgb_format_cmd_compat(cfg, false, tmp, sizeof(tmp))) {
            return false;
        }
        total = strlen(tmp);
    } else {
        for(uint8_t slot = 0; slot < (uint8_t)G5_RGB_SLOT_COUNT; slot++) {
            char line[G5_RGB_CMD_BUF_MIN];
            if(!g5_rgb_format_slot_cmd(cfg, slot, line, sizeof(line))) {
                return false;
            }
            const size_t n = strlen(line);
            if(total + n >= sizeof(tmp)) {
                return false;
            }
            memcpy(tmp + total, line, n);
            total += n;
        }
        {
            char line[G5_RGB_CMD_BUF_MIN];
            if(!g5_rgb_format_fx_cmd(cfg->action_fx, line, sizeof(line))) {
                return false;
            }
            const size_t n = strlen(line);
            if(total + n >= sizeof(tmp)) {
                return false;
            }
            memcpy(tmp + total, line, n);
            total += n;
        }
        {
            char line[G5_RGB_CMD_BUF_MIN];
            if(!g5_rgb_format_cmd_compat(cfg, true, line, sizeof(line))) {
                return false;
            }
            const size_t n = strlen(line);
            if(total + n >= sizeof(tmp)) {
                return false;
            }
            memcpy(tmp + total, line, n);
            total += n;
        }
        tmp[total] = '\0';
    }

    if(total >= out_sz) {
        return false;
    }

    memcpy(out, tmp, total + 1u);
    if(out_len != NULL) {
        *out_len = total;
    }
    return true;
}

bool g5_rgb_fw_has_cap(const char* caps) {
    if(caps == NULL || caps[0] == '\0') {
        return false;
    }
    return strchr(caps, G5_RGB_CAP_CHAR) != NULL;
}

bool g5_rgb_fw_has_pro_cap(const char* caps) {
    if(caps == NULL || caps[0] == '\0') {
        return false;
    }
    return strchr(caps, G5_RGB_PRO_CAP_CHAR) != NULL;
}

bool g5_rgb_flipper_led_allowed(const G5RgbUserConfig* cfg) {
    if(!g5_rgb_user_config_is_valid(cfg)) {
        return false;
    }
    return cfg->theme != (uint8_t)G5_RGB_THEME_STEALTH &&
           cfg->flipper_led == (uint8_t)G5_RGB_FLIPPER_LED_SYNC;
}

/*
 * Eye-safe Flipper onboard RGB LED peak caps per Brightness tier (0..255).
 * Flipper's front lightpipe is directly beside the screen, so 50% defaults to
 * 72/255 (~28% duty) for crisp color without glare, scaling smoothly 18..200.
 */
static const uint8_t kFlipperBrightCap[G5_RGB_BRI_COUNT] = {
    18u,  /* 10% */
    36u,  /* 25% */
    72u,  /* 50% (default) */
    128u, /* 75% */
    200u, /* 100% */
};

/* Base semantic colors aligned 1:1 with firmware/5ghost-fw/src/rgb/rgb_engine.cpp. */
static const G5RgbColor kFlipperStateColors[G5_FLED_COUNT] = {
    {0x00u, 0x00u, 0x00u}, /* G5_FLED_OFF */
    {0x00u, 0xDCu, 0xFFu}, /* G5_FLED_IDLE (overridden by active theme) */
    {0x00u, 0xFFu, 0x5Fu}, /* G5_FLED_SCAN_WIFI (2.4G emerald radar) */
    {0x00u, 0x91u, 0xFFu}, /* G5_FLED_SCAN_5G (5G sky-blue radar) */
    {0x6Eu, 0xFFu, 0x28u}, /* G5_FLED_SCAN_STA (laser lime-green) */
    {0x37u, 0x23u, 0xFFu}, /* G5_FLED_SCAN_BLE (deep electric indigo) */
    {0x70u, 0xEEu, 0xFFu}, /* G5_FLED_SCAN_GATT (ice-white <-> cyan probe) */
    {0xFFu, 0x0Au, 0x0Fu}, /* G5_FLED_ATTACK_DEAUTH (tactical crimson) */
    {0xFFu, 0x32u, 0x08u}, /* G5_FLED_ATTACK_DEAUTH_MULTI (crimson-orange burst) */
    {0xFFu, 0x00u, 0xB9u}, /* G5_FLED_ATTACK_BEACON (vivid magenta) */
    {0xFFu, 0x42u, 0xDFu}, /* G5_FLED_ATTACK_BEACON_SPAM (hot-pink magenta) */
    {0xFFu, 0x5Fu, 0x00u}, /* G5_FLED_ATTACK_BLE_ADV (flame orange) */
    {0xB4u, 0xEBu, 0xFFu}, /* G5_FLED_CAPTURE_HS (arctic ice-white base) */
    {0x14u, 0x8Cu, 0xFFu}, /* G5_FLED_CAPTURE_PMKID (steel-blue stage 0) */
    {0xA5u, 0x00u, 0xFFu}, /* G5_FLED_EVIL_PORTAL (phantom violet) */
    {0x00u, 0xFFu, 0xDCu}, /* G5_FLED_BLE_IBEACON (seafoam-cyan lighthouse) */
    {0x87u, 0x14u, 0xFFu}, /* G5_FLED_BLE_BADBLE_WAIT (deep violet pairing) */
    {0x60u, 0xB8u, 0xFFu}, /* G5_FLED_BLE_BADBLE_TYPE (electric blue-white arc) */
};

/* Handshake EAPOL progress (0..4): arctic ice-white escalating to pure emerald. */
static const G5RgbColor kFlipperHsStageColors[5] = {
    {0xB4u, 0xEBu, 0xFFu}, /* 0 frames */
    {0x87u, 0xF0u, 0xD8u}, /* 1 frame  */
    {0x5Au, 0xF5u, 0xB4u}, /* 2 frames */
    {0x2Du, 0xFAu, 0x9Au}, /* 3 frames */
    {0x00u, 0xFFu, 0x96u}, /* 4+ frames */
};

/* PMKID 4-stage escalation: sync -> auth -> assoc -> waitm1. */
static const G5RgbColor kFlipperPmkidStageColors[4] = {
    {0x14u, 0x8Cu, 0xFFu}, /* 0: sync (steel blue) */
    {0x87u, 0x41u, 0xFFu}, /* 1: auth (indigo purple) */
    {0xFFu, 0x82u, 0x0Fu}, /* 2: assoc (fiery orange) */
    {0xFFu, 0xD2u, 0x1Eu}, /* 3: waitm1 (bright gold) */
};

/* Transient alert / capture event colors aligned with BW16 Overlays. */
static const G5RgbColor kFlipperEventColors[G5_FLED_EVT_COUNT] = {
    {0x00u, 0xFFu, 0x6Eu}, /* G5_FLED_EVT_EAPOL_HIT (emerald flash) */
    {0x00u, 0xFFu, 0x96u}, /* G5_FLED_EVT_HS_COMPLETE (ghost emerald halo) */
    {0xFFu, 0xE6u, 0x50u}, /* G5_FLED_EVT_PMKID_WIN (gold celebratory flash) */
    {0xFFu, 0xC3u, 0x00u}, /* G5_FLED_EVT_EVIL_CRED (gold-emerald lure hit) */
    {0xFFu, 0x5Fu, 0x00u}, /* G5_FLED_EVT_BLE_FLIPPER (Flipper orange) */
    {0xFFu, 0xA0u, 0x00u}, /* G5_FLED_EVT_BLE_TRACKER (amber tracker alert) */
    {0x00u, 0xE6u, 0x5Au}, /* G5_FLED_EVT_SAVE_OK (soft emerald save confirm) */
    {0xFFu, 0x18u, 0x20u}, /* G5_FLED_EVT_SAVE_ERR (tactical red save error) */
};

static bool flipper_state_is_scan(G5FlipperLedState state) {
    return state == G5_FLED_SCAN_WIFI || state == G5_FLED_SCAN_5G ||
           state == G5_FLED_SCAN_STA || state == G5_FLED_SCAN_BLE ||
           state == G5_FLED_SCAN_GATT;
}

static bool flipper_state_is_attack(G5FlipperLedState state) {
    return state == G5_FLED_ATTACK_DEAUTH || state == G5_FLED_ATTACK_DEAUTH_MULTI ||
           state == G5_FLED_ATTACK_BEACON || state == G5_FLED_ATTACK_BEACON_SPAM ||
           state == G5_FLED_ATTACK_BLE_ADV;
}

static G5RgbColor flipper_theme_color(const G5RgbUserConfig* cfg) {
    switch(cfg->theme) {
    case G5_RGB_THEME_TACTICAL:
        return (G5RgbColor){0xD7u, 0x5Fu, 0x00u};
    case G5_RGB_THEME_CYBER:
        return (G5RgbColor){0x00u, 0xF5u, 0xFFu};
    case G5_RGB_THEME_PULSE:
        return (G5RgbColor){0x00u, 0xEBu, 0xA5u};
    case G5_RGB_THEME_CUSTOM_BREATH:
    case G5_RGB_THEME_CUSTOM_SOLID:
        return cfg->slot_auto[G5_RGB_SLOT_IDLE] ? g5_rgb_default_custom_color() :
                                                  cfg->slot_color[G5_RGB_SLOT_IDLE];
    case G5_RGB_THEME_STEALTH:
        return (G5RgbColor){0x00u, 0x00u, 0x00u};
    case G5_RGB_THEME_GHOST:
    default:
        return (G5RgbColor){0x00u, 0xDCu, 0xFFu};
    }
}

static uint8_t scale_channel_u8(uint8_t ch, uint32_t num, uint32_t den) {
    if(ch == 0u || num == 0u || den == 0u) {
        return 0u;
    }
    uint32_t v = ((uint32_t)ch * num + (den / 2u)) / den;
    if(v == 0u) {
        v = 1u; /* Preserve non-zero chroma at low brightness tiers */
    }
    if(v > 255u) {
        v = 255u;
    }
    return (uint8_t)v;
}

static G5RgbColor scale_flipper_color(
    G5RgbColor col,
    uint8_t bright_idx,
    bool tactical_active_cap,
    bool idle_attenuate,
    bool event_boost) {
    if(col.r == 0u && col.g == 0u && col.b == 0u) {
        return col;
    }

    if(tactical_active_cap) {
        /* Match BW16 apply_tactical_glare_cap: R/G * 0.45, B * 0.32 */
        col.r = scale_channel_u8(col.r, 45u, 100u);
        col.g = scale_channel_u8(col.g, 45u, 100u);
        col.b = scale_channel_u8(col.b, 32u, 100u);
    }

    uint32_t cap = (uint32_t)kFlipperBrightCap[bright_idx];
    if(idle_attenuate) {
        /* Match SPEC: IDLE peak <= 65% so active states pop clearly */
        cap = (cap * 65u + 50u) / 100u;
    } else if(event_boost) {
        /* Transient alerts pop ~25% above steady base without clipping harsh */
        cap = (cap * 125u + 50u) / 100u;
        if(cap > 255u) {
            cap = 255u;
        }
    }

    G5RgbColor out;
    out.r = scale_channel_u8(col.r, cap, 255u);
    out.g = scale_channel_u8(col.g, cap, 255u);
    out.b = scale_channel_u8(col.b, cap, 255u);
    return out;
}

bool g5_rgb_flipper_resolve_state(
    const G5RgbUserConfig* cfg,
    G5FlipperLedState state,
    uint8_t sub_stage,
    G5RgbColor* out) {
    if(out != NULL) {
        out->r = 0u;
        out->g = 0u;
        out->b = 0u;
    }
    if(out == NULL || !g5_rgb_flipper_led_allowed(cfg) || state == G5_FLED_OFF ||
       state >= G5_FLED_COUNT) {
        return false;
    }

    G5RgbColor raw;
    const bool is_idle = (state == G5_FLED_IDLE);
    if(is_idle || cfg->action_fx == (uint8_t)G5_RGB_FX_AMBIENT ||
       cfg->action_fx == (uint8_t)G5_RGB_FX_SIGNATURE) {
        raw = flipper_theme_color(cfg);
    } else if(flipper_state_is_scan(state) && !cfg->slot_auto[G5_RGB_SLOT_SCAN]) {
        raw = cfg->slot_color[G5_RGB_SLOT_SCAN];
    } else if(flipper_state_is_attack(state) && !cfg->slot_auto[G5_RGB_SLOT_ATTACK]) {
        raw = cfg->slot_color[G5_RGB_SLOT_ATTACK];
    } else if(state == G5_FLED_CAPTURE_HS) {
        const uint8_t idx = (sub_stage > 4u) ? 4u : sub_stage;
        raw = kFlipperHsStageColors[idx];
    } else if(state == G5_FLED_CAPTURE_PMKID) {
        const uint8_t idx = (sub_stage > 3u) ? 3u : sub_stage;
        raw = kFlipperPmkidStageColors[idx];
    } else {
        raw = kFlipperStateColors[state];
    }

    if(raw.r == 0u && raw.g == 0u && raw.b == 0u) {
        return false;
    }

    const bool ambient_idle = (is_idle || cfg->action_fx == (uint8_t)G5_RGB_FX_AMBIENT);
    /* Match BW16 rgb_engine.cpp: IDLE and Ambient render idle theme directly without
     * stacking active Tactical glare attenuation on top of dim amber. */
    const bool tactical_cap = (!ambient_idle && cfg->theme == (uint8_t)G5_RGB_THEME_TACTICAL);
    *out = scale_flipper_color(raw, cfg->bright, tactical_cap, ambient_idle, false);
    return (out->r != 0u || out->g != 0u || out->b != 0u);
}

bool g5_rgb_flipper_resolve_event(
    const G5RgbUserConfig* cfg,
    G5FlipperLedEvent evt,
    G5RgbColor* out) {
    if(out != NULL) {
        out->r = 0u;
        out->g = 0u;
        out->b = 0u;
    }
    if(out == NULL || !g5_rgb_flipper_led_allowed(cfg) ||
       cfg->reactive == (uint8_t)G5_RGB_REACTIVE_CALM || evt >= G5_FLED_EVT_COUNT) {
        return false;
    }

    const G5RgbColor raw = kFlipperEventColors[evt];
    const bool tactical_cap = (cfg->theme == (uint8_t)G5_RGB_THEME_TACTICAL);
    *out = scale_flipper_color(raw, cfg->bright, tactical_cap, false, true);
    return (out->r != 0u || out->g != 0u || out->b != 0u);
}

G5FlipperLedState g5_rgb_flipper_state_for_show(uint8_t show_id) {
    switch(show_id) {
    case G5_RGB_SHOW_IDLE:
    case G5_RGB_SHOW_AUTO_TOUR:
        return G5_FLED_IDLE;
    case G5_RGB_SHOW_SCAN_2G:
        return G5_FLED_SCAN_WIFI;
    case G5_RGB_SHOW_SCAN_5G:
        return G5_FLED_SCAN_5G;
    case G5_RGB_SHOW_DEAUTH_MULTI:
        return G5_FLED_ATTACK_DEAUTH_MULTI;
    case G5_RGB_SHOW_BEACON_SPAM:
        return G5_FLED_ATTACK_BEACON_SPAM;
    case G5_RGB_SHOW_EVIL_PORTAL:
        return G5_FLED_EVIL_PORTAL;
    case G5_RGB_SHOW_EAPOL_WIN:
        return G5_FLED_CAPTURE_HS;
    case G5_RGB_SHOW_BADBLE_TYPE:
        return G5_FLED_BLE_BADBLE_TYPE;
    case G5_RGB_SHOW_OFF:
    default:
        return G5_FLED_OFF;
    }
}

G5FlipperLedState g5_rgb_flipper_state_for_slot(uint8_t slot) {
    switch(slot) {
    case G5_RGB_SLOT_IDLE:
        return G5_FLED_IDLE;
    case G5_RGB_SLOT_SCAN:
        return G5_FLED_SCAN_WIFI;
    case G5_RGB_SLOT_ATTACK:
        return G5_FLED_ATTACK_DEAUTH_MULTI;
    default:
        return G5_FLED_OFF;
    }
}

bool g5_rgb_flipper_resolve_slot_preview(
    const G5RgbUserConfig* cfg,
    uint8_t slot,
    G5RgbColor* out) {
    if(out != NULL) {
        out->r = 0u;
        out->g = 0u;
        out->b = 0u;
    }
    if(out == NULL || !g5_rgb_flipper_led_allowed(cfg) || slot >= (uint8_t)G5_RGB_SLOT_COUNT) {
        return false;
    }

    G5RgbColor raw;
    if(slot == (uint8_t)G5_RGB_SLOT_IDLE) {
        raw = cfg->slot_auto[G5_RGB_SLOT_IDLE] ? g5_rgb_default_custom_color() :
                                                 cfg->slot_color[G5_RGB_SLOT_IDLE];
    } else if(!cfg->slot_auto[slot]) {
        raw = cfg->slot_color[slot];
    } else if(slot == (uint8_t)G5_RGB_SLOT_SCAN) {
        raw = kFlipperStateColors[G5_FLED_SCAN_WIFI];
    } else {
        raw = kFlipperStateColors[G5_FLED_ATTACK_DEAUTH_MULTI];
    }

    if(raw.r == 0u && raw.g == 0u && raw.b == 0u) {
        return false;
    }

    const bool is_idle = (slot == (uint8_t)G5_RGB_SLOT_IDLE);
    const bool tactical_cap = (!is_idle && cfg->theme == (uint8_t)G5_RGB_THEME_TACTICAL);
    *out = scale_flipper_color(raw, cfg->bright, tactical_cap, is_idle, false);
    return (out->r != 0u || out->g != 0u || out->b != 0u);
}

void g5_fled_pool_init(G5FledPoolState* pool, uint32_t now_tick) {
    if(pool == NULL) {
        return;
    }
    memset(pool, 0, sizeof(*pool));
    pool->queue_tail_tick = now_tick;
    pool->last_pulse_tick = now_tick;
}

void g5_fled_pool_note_delay(G5FledPoolState* pool, uint32_t now_tick, uint32_t dur_ticks) {
    if(pool == NULL) {
        return;
    }
    if((int32_t)(pool->queue_tail_tick - now_tick) < 0) {
        pool->queue_tail_tick = now_tick;
    }
    pool->queue_tail_tick += dur_ticks;
}

bool g5_fled_pool_acquire(
    G5FledPoolState* pool,
    uint32_t now_tick,
    bool pulse,
    bool high_prio,
    uint32_t pulse_min_gap_ticks,
    uint32_t seq_dur_ticks,
    uint32_t guard_ticks,
    uint8_t* out_slot) {
    if(pool == NULL || out_slot == NULL) {
        return false;
    }
    if(pulse && !high_prio && pool->pulse_seen &&
       (uint32_t)(now_tick - pool->last_pulse_tick) < pulse_min_gap_ticks) {
        return false;
    }

    uint8_t chosen = G5_FLED_RING_SLOTS;
    for(uint8_t k = 0u; k < G5_FLED_RING_SLOTS; k++) {
        const uint8_t cand = (uint8_t)((pool->ring_idx + k) & (G5_FLED_RING_SLOTS - 1u));
        if(!pool->in_use[cand] || (int32_t)(now_tick - pool->safe_after_tick[cand]) >= 0) {
            chosen = cand;
            pool->ring_idx = (uint8_t)((cand + 1u) & (G5_FLED_RING_SLOTS - 1u));
            break;
        }
    }
    if(chosen >= G5_FLED_RING_SLOTS) {
        return false;
    }

    g5_fled_pool_note_delay(pool, now_tick, seq_dur_ticks);
    pool->safe_after_tick[chosen] = pool->queue_tail_tick + guard_ticks;
    pool->in_use[chosen] = true;
    if(pulse) {
        pool->last_pulse_tick = now_tick;
        pool->pulse_seen = true;
    }
    *out_slot = chosen;
    return true;
}
