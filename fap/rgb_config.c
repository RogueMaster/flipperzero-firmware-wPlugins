/*
 * 5Ghost WiFi Lab — FAP RGB configuration, serialization, UART command
 * formatting, capability detection, and Flipper LED gating.
 *
 * Pure C11, zero Flipper SDK dependencies, small stack footprint for 2KB FAP stack.
 *
 * Copyright (c) 2026 PINGEQUA. Clean-room original.
 */
#include "rgb_config.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    G5_RGB_KEY_THEME = 1u << 0,
    G5_RGB_KEY_BRIGHT = 1u << 1,
    G5_RGB_KEY_REACTIVE = 1u << 2,
    G5_RGB_KEY_FLIPPER_LED = 1u << 3,
    G5_RGB_KEY_ALL =
        G5_RGB_KEY_THEME | G5_RGB_KEY_BRIGHT | G5_RGB_KEY_REACTIVE | G5_RGB_KEY_FLIPPER_LED
};

static const char* const kThemeLabels[G5_RGB_THEME_COUNT] = {
    "Ghost",
    "Tactical",
    "Cyber",
    "Pulse",
    "Stealth",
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
};

static const char* const kFlipperLedLabels[G5_RGB_FLIPPER_LED_COUNT] = {
    "Sync",
    "BW16 Only",
};

static bool is_hspace(char c) {
    return c == ' ' || c == '\t';
}

static bool slice_equals(const char* start, const char* end, const char* literal) {
    const size_t len = (size_t)(end - start);
    const size_t lit_len = strlen(literal);
    return len == lit_len && memcmp(start, literal, len) == 0;
}

static bool parse_u8_in_range(
    const char* start,
    const char* end,
    uint8_t max_exclusive,
    uint8_t* out_val) {
    if(start == NULL || end == NULL || out_val == NULL || start >= end) {
        return false;
    }
    /* Reject signs (+/-), control chars, and non-digits; base-10 unsigned digits only. */
    if(*start < '0' || *start > '9') {
        return false;
    }

    errno = 0;
    char* endptr = NULL;
    const long val = strtol(start, &endptr, 10);
    if(errno != 0 || endptr != end) {
        return false;
    }
    if(val < 0 || val >= (long)max_exclusive) {
        return false;
    }

    *out_val = (uint8_t)val;
    return true;
}

G5RgbUserConfig g5_rgb_default_user_config(void) {
    G5RgbUserConfig cfg;
    cfg.theme = (uint8_t)G5_RGB_THEME_GHOST;
    cfg.bright = (uint8_t)G5_RGB_BRI_50;
    cfg.reactive = (uint8_t)G5_RGB_REACTIVE_ON;
    cfg.flipper_led = (uint8_t)G5_RGB_FLIPPER_LED_SYNC;
    return cfg;
}

bool g5_rgb_user_config_is_valid(const G5RgbUserConfig* cfg) {
    if(cfg == NULL) {
        return false;
    }
    return cfg->theme < (uint8_t)G5_RGB_THEME_COUNT &&
           cfg->bright < (uint8_t)G5_RGB_BRI_COUNT &&
           cfg->reactive < (uint8_t)G5_RGB_REACTIVE_COUNT &&
           cfg->flipper_led < (uint8_t)G5_RGB_FLIPPER_LED_COUNT;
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

bool g5_rgb_config_serialize(
    const G5RgbUserConfig* cfg,
    char* out,
    size_t out_sz,
    size_t* out_len) {
    char tmp[G5_RGB_TEXT_BUF_MIN];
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

    n = snprintf(
        tmp,
        sizeof(tmp),
        "theme=%u\nbright=%u\nreactive=%u\nflipper_led=%u\n",
        (unsigned int)cfg->theme,
        (unsigned int)cfg->bright,
        (unsigned int)cfg->reactive,
        (unsigned int)cfg->flipper_led);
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
    unsigned int seen_mask = 0;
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
        if(slice_equals(key_start, key_end, "theme")) {
            if(parse_u8_in_range(val_start, val_end, (uint8_t)G5_RGB_THEME_COUNT, &parsed)) {
                out->theme = parsed;
                seen_mask |= G5_RGB_KEY_THEME;
            } else {
                out->theme = defaults.theme;
                seen_mask &= ~G5_RGB_KEY_THEME;
                has_error = true;
            }
        } else if(slice_equals(key_start, key_end, "bright")) {
            if(parse_u8_in_range(val_start, val_end, (uint8_t)G5_RGB_BRI_COUNT, &parsed)) {
                out->bright = parsed;
                seen_mask |= G5_RGB_KEY_BRIGHT;
            } else {
                out->bright = defaults.bright;
                seen_mask &= ~G5_RGB_KEY_BRIGHT;
                has_error = true;
            }
        } else if(slice_equals(key_start, key_end, "reactive")) {
            if(parse_u8_in_range(val_start, val_end, (uint8_t)G5_RGB_REACTIVE_COUNT, &parsed)) {
                out->reactive = parsed;
                seen_mask |= G5_RGB_KEY_REACTIVE;
            } else {
                out->reactive = defaults.reactive;
                seen_mask &= ~G5_RGB_KEY_REACTIVE;
                has_error = true;
            }
        } else if(slice_equals(key_start, key_end, "flipper_led")) {
            if(parse_u8_in_range(
                   val_start, val_end, (uint8_t)G5_RGB_FLIPPER_LED_COUNT, &parsed)) {
                out->flipper_led = parsed;
                seen_mask |= G5_RGB_KEY_FLIPPER_LED;
            } else {
                out->flipper_led = defaults.flipper_led;
                seen_mask &= ~G5_RGB_KEY_FLIPPER_LED;
                has_error = true;
            }
        } else {
            /* Unknown key: ignore for forward compatibility. */
            continue;
        }
    }

    return !has_error && (seen_mask == G5_RGB_KEY_ALL);
}

bool g5_rgb_format_cmd(const G5RgbUserConfig* cfg, char* out, size_t out_sz) {
    char tmp[G5_RGB_CMD_BUF_MIN];
    int n;

    if(out != NULL && out_sz > 0) {
        out[0] = '\0';
    }
    if(!g5_rgb_user_config_is_valid(cfg) || out == NULL || out_sz == 0) {
        return false;
    }

    n = snprintf(
        tmp,
        sizeof(tmp),
        "RGB %u %u %u\n",
        (unsigned int)cfg->theme,
        (unsigned int)cfg->bright,
        (unsigned int)cfg->reactive);
    if(n < 0 || (size_t)n >= sizeof(tmp) || (size_t)n >= out_sz) {
        return false;
    }

    memcpy(out, tmp, (size_t)n + 1u);
    return true;
}

bool g5_rgb_fw_has_cap(const char* caps) {
    if(caps == NULL || caps[0] == '\0') {
        return false;
    }
    return strchr(caps, G5_RGB_CAP_CHAR) != NULL;
}

bool g5_rgb_flipper_led_allowed(const G5RgbUserConfig* cfg) {
    if(!g5_rgb_user_config_is_valid(cfg)) {
        return false;
    }
    return cfg->theme != (uint8_t)G5_RGB_THEME_STEALTH &&
           cfg->flipper_led == (uint8_t)G5_RGB_FLIPPER_LED_SYNC;
}
