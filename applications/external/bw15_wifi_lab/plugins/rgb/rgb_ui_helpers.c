/*
 * 5Ghost WiFi Lab — RGB Pro UI labels, 16-preset hardware-calibrated palette,
 * slot label formatter, rgb.txt serializer, and Live Showcase helpers.
 * Compiled into 5ghost_plugin_rgb.fal (zero link dependency on host .fap) and
 * linked alongside fap/rgb_config.c in host C11 unit tests.
 */
#include "../../rgb_config.h"

#include <stdio.h>
#include <string.h>

static const char kUiHexDigits[16] = {
    '0',
    '1',
    '2',
    '3',
    '4',
    '5',
    '6',
    '7',
    '8',
    '9',
    'A',
    'B',
    'C',
    'D',
    'E',
    'F',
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

static bool ui_cfg_valid(const G5RgbUserConfig* cfg) {
    return cfg != NULL && cfg->theme < (uint8_t)G5_RGB_THEME_COUNT &&
           cfg->bright < (uint8_t)G5_RGB_BRI_COUNT &&
           cfg->reactive < (uint8_t)G5_RGB_REACTIVE_COUNT &&
           cfg->flipper_led < (uint8_t)G5_RGB_FLIPPER_LED_COUNT &&
           cfg->action_fx < (uint8_t)G5_RGB_FX_COUNT;
}

static bool ui_copy_checked(const char* src, size_t src_len, char* out, size_t out_sz) {
    if(out == NULL || out_sz == 0 || src_len >= out_sz) return false;
    memcpy(out, src, src_len);
    out[src_len] = '\0';
    return true;
}

static bool ui_fmt_hex(G5RgbColor color, bool with_hash, char* out, size_t out_sz) {
    const size_t needed = with_hash ? 8u : 7u;
    if(out != NULL && out_sz > 0) out[0] = '\0';
    if(out == NULL || out_sz < needed) return false;
    size_t pos = 0;
    if(with_hash) out[pos++] = '#';
    out[pos++] = kUiHexDigits[(color.r >> 4) & 0x0Fu];
    out[pos++] = kUiHexDigits[color.r & 0x0Fu];
    out[pos++] = kUiHexDigits[(color.g >> 4) & 0x0Fu];
    out[pos++] = kUiHexDigits[color.g & 0x0Fu];
    out[pos++] = kUiHexDigits[(color.b >> 4) & 0x0Fu];
    out[pos++] = kUiHexDigits[color.b & 0x0Fu];
    out[pos] = '\0';
    return true;
}

static bool ui_fmt_slot_token(bool use_auto, G5RgbColor color, char out[8]) {
    if(use_auto) {
        memcpy(out, "AUTO", 5u);
        return true;
    }
    return ui_fmt_hex(color, false, out, 8u);
}

const char* g5_rgb_theme_label(uint8_t theme) {
    return (theme < (uint8_t)G5_RGB_THEME_COUNT) ? kThemeLabels[theme] : "?";
}

const char* g5_rgb_bright_label(uint8_t bright) {
    return (bright < (uint8_t)G5_RGB_BRI_COUNT) ? kBrightLabels[bright] : "?";
}

const char* g5_rgb_reactive_label(uint8_t reactive) {
    return (reactive < (uint8_t)G5_RGB_REACTIVE_COUNT) ? kReactiveLabels[reactive] : "?";
}

const char* g5_rgb_flipper_led_label(uint8_t flipper_led) {
    return (flipper_led < (uint8_t)G5_RGB_FLIPPER_LED_COUNT) ? kFlipperLedLabels[flipper_led] :
                                                               "?";
}

const char* g5_rgb_action_fx_label(uint8_t action_fx) {
    return (action_fx < (uint8_t)G5_RGB_FX_COUNT) ? kActionFxLabels[action_fx] : "?";
}

const char* g5_rgb_slot_label(uint8_t slot) {
    return (slot < (uint8_t)G5_RGB_SLOT_COUNT) ? kSlotLabels[slot] : "?";
}

const char* g5_rgb_show_label(uint8_t show_id) {
    return (show_id < (uint8_t)G5_RGB_SHOW_COUNT) ? kShowLabels[show_id] : "?";
}

const G5RgbPreset* g5_rgb_preset_get(uint8_t index) {
    return (index < (uint8_t)G5_RGB_PRESET_COUNT) ? &kPresets[index] : NULL;
}

const char* g5_rgb_preset_label(uint8_t index) {
    return (index < (uint8_t)G5_RGB_PRESET_COUNT) ? kPresets[index].name : "?";
}

int g5_rgb_preset_find(G5RgbColor color) {
    for(size_t i = 0; i < (size_t)G5_RGB_PRESET_COUNT; i++) {
        const G5RgbColor p = kPresets[i].rgb;
        if(p.r == color.r && p.g == color.g && p.b == color.b) {
            return (int)i;
        }
    }
    return -1;
}

bool g5_rgb_format_slot_label(const G5RgbUserConfig* cfg, uint8_t slot, char* out, size_t out_sz) {
    if(out != NULL && out_sz > 0) out[0] = '\0';
    if(!ui_cfg_valid(cfg) || slot >= (uint8_t)G5_RGB_SLOT_COUNT || out == NULL || out_sz == 0) {
        return false;
    }
    if(cfg->slot_auto[slot]) {
        return ui_copy_checked("AUTO", 4u, out, out_sz);
    }
    const int preset_idx = g5_rgb_preset_find(cfg->slot_color[slot]);
    if(preset_idx >= 0) {
        const char* name = kPresets[preset_idx].name;
        return ui_copy_checked(name, strlen(name), out, out_sz);
    }
    return ui_fmt_hex(cfg->slot_color[slot], true, out, out_sz);
}

bool g5_rgb_config_serialize(const G5RgbUserConfig* cfg, char* out, size_t out_sz, size_t* out_len) {
    char tmp[G5_RGB_TEXT_BUF_MIN];
    char tok_idle[8];
    char tok_scan[8];
    char tok_attack[8];

    if(out_len != NULL) *out_len = 0;
    if(out != NULL && out_sz > 0) out[0] = '\0';
    if(!ui_cfg_valid(cfg) || out == NULL || out_sz == 0) return false;

    if(!ui_fmt_slot_token(
           cfg->slot_auto[G5_RGB_SLOT_IDLE], cfg->slot_color[G5_RGB_SLOT_IDLE], tok_idle) ||
       !ui_fmt_slot_token(
           cfg->slot_auto[G5_RGB_SLOT_SCAN], cfg->slot_color[G5_RGB_SLOT_SCAN], tok_scan) ||
       !ui_fmt_slot_token(
           cfg->slot_auto[G5_RGB_SLOT_ATTACK], cfg->slot_color[G5_RGB_SLOT_ATTACK], tok_attack)) {
        return false;
    }

    const int n = snprintf(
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
    if(n < 0 || (size_t)n >= sizeof(tmp) || (size_t)n >= out_sz) return false;

    memcpy(out, tmp, (size_t)n + 1u);
    if(out_len != NULL) *out_len = (size_t)n;
    return true;
}

bool g5_rgb_format_show_cmd(uint8_t show_id, char* out, size_t out_sz) {
    char tmp[G5_RGB_CMD_BUF_MIN];
    if(out != NULL && out_sz > 0) out[0] = '\0';
    if(show_id >= (uint8_t)G5_RGB_SHOW_COUNT || out == NULL || out_sz == 0) return false;

    const int n = snprintf(tmp, sizeof(tmp), "RGBSHOW %u\n", (unsigned int)show_id);
    if(n < 0 || (size_t)n >= sizeof(tmp) || (size_t)n >= out_sz) return false;

    memcpy(out, tmp, (size_t)n + 1u);
    return true;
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
