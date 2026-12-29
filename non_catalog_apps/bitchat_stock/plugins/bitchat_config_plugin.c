#include "bitchat_plugins.h"

#include <flipper_application/flipper_application.h>
#include <stdio.h>
#include <string.h>

static const char* alert_mode_key(BitchatAlertMode mode) {
    switch(mode) {
    case BitchatAlertAll:
        return "all";
    case BitchatAlertVibeLed:
        return "vibe_led";
    case BitchatAlertLedOnly:
        return "led";
    case BitchatAlertOff:
        return "off";
    default:
        return "all";
    }
}

static bool alert_mode_parse(const char* s, BitchatAlertMode* out_mode) {
    if(!s || !out_mode) return false;
    if(strcmp(s, "all") == 0 || strcmp(s, "on") == 0 || strcmp(s, "0") == 0) {
        *out_mode = BitchatAlertAll;
        return true;
    }
    if(strcmp(s, "vibe_led") == 0 || strcmp(s, "vibe") == 0 || strcmp(s, "1") == 0) {
        *out_mode = BitchatAlertVibeLed;
        return true;
    }
    if(strcmp(s, "led") == 0 || strcmp(s, "led_only") == 0 || strcmp(s, "2") == 0) {
        *out_mode = BitchatAlertLedOnly;
        return true;
    }
    if(strcmp(s, "off") == 0 || strcmp(s, "3") == 0) {
        *out_mode = BitchatAlertOff;
        return true;
    }
    return false;
}

static const char* const k_default_presets[] = {
    "Hello from Flipper!",
    "Copy",
    "On my way",
    "Where are you?",
    "OK",
};

static void presets_init_defaults(BitchatPresets* p) {
    if(!p) return;
    memset(p, 0, sizeof(*p));
    size_t n = sizeof(k_default_presets) / sizeof(k_default_presets[0]);
    for(size_t i = 0; i < n && i < BITCHAT_MAX_PRESETS; i++) {
        size_t len = strlen(k_default_presets[i]);
        if(len > BITCHAT_MAX_PRESET_LEN) len = BITCHAT_MAX_PRESET_LEN;
        memcpy(p->items[p->count], k_default_presets[i], len);
        p->items[p->count][len] = '\0';
        p->count++;
    }
}

static bool presets_add_line(BitchatPresets* p, const char* line, size_t line_len) {
    if(!p || !line || p->count >= BITCHAT_MAX_PRESETS) return false;

    while(line_len > 0 && (*line == ' ' || *line == '\t' || *line == '\r' || *line == '\n')) {
        line++;
        line_len--;
    }
    while(line_len > 0 && (line[line_len - 1] == ' ' || line[line_len - 1] == '\t' ||
                           line[line_len - 1] == '\r' || line[line_len - 1] == '\n')) {
        line_len--;
    }
    if(line_len == 0 || line[0] == '#') return false;

    size_t cp = (line_len <= BITCHAT_MAX_PRESET_LEN) ? line_len : BITCHAT_MAX_PRESET_LEN;
    if(cp < line_len) {
        while(cp > 0 && ((uint8_t)line[cp] & 0xC0U) == 0x80U) {
            cp--;
        }
    }
    if(cp == 0) return false;

    memcpy(p->items[p->count], line, cp);
    p->items[p->count][cp] = '\0';
    p->count++;
    return true;
}

static bool presets_parse_buffer(BitchatPresets* p, const char* text, size_t text_len) {
    if(!p || !text) return false;
    memset(p, 0, sizeof(*p));

    size_t pos = 0;
    while(pos < text_len && p->count < BITCHAT_MAX_PRESETS) {
        size_t start = pos;
        while(pos < text_len && text[pos] != '\n')
            pos++;
        size_t line_len = pos - start;
        presets_add_line(p, text + start, line_len);
        if(pos < text_len && text[pos] == '\n') pos++;
    }
    return p->count > 0;
}

static void cfg_bytes_to_hex(const uint8_t* in, size_t len, char* out) {
    static const char hex[] = "0123456789abcdef";
    for(size_t i = 0; i < len; i++) {
        out[i * 2] = hex[(in[i] >> 4) & 0x0F];
        out[i * 2 + 1] = hex[in[i] & 0x0F];
    }
    out[len * 2] = '\0';
}

static bool cfg_hex_to_bytes(const char* hex, uint8_t* out, size_t len) {
    if(strlen(hex) < len * 2) return false;
    for(size_t i = 0; i < len; i++) {
        uint8_t hi = 0, lo = 0;
        char c0 = hex[i * 2], c1 = hex[i * 2 + 1];
        if(c0 >= '0' && c0 <= '9')
            hi = (uint8_t)(c0 - '0');
        else if(c0 >= 'a' && c0 <= 'f')
            hi = (uint8_t)(c0 - 'a' + 10);
        else if(c0 >= 'A' && c0 <= 'F')
            hi = (uint8_t)(c0 - 'A' + 10);
        else
            return false;

        if(c1 >= '0' && c1 <= '9')
            lo = (uint8_t)(c1 - '0');
        else if(c1 >= 'a' && c1 <= 'f')
            lo = (uint8_t)(c1 - 'a' + 10);
        else if(c1 >= 'A' && c1 <= 'F')
            lo = (uint8_t)(c1 - 'A' + 10);
        else
            return false;

        out[i] = (uint8_t)((hi << 4) | lo);
    }
    return true;
}

static void config_parse(const char* text, BitchatConfig* out) {
    if(!out) return;
    memset(out, 0, sizeof(*out));
    snprintf(out->nickname, sizeof(out->nickname), "flipper");
    out->alert_mode = BitchatAlertAll;
    if(!text) return;

    const char* p = text;
    while(*p != '\0') {
        const char* nl = strchr(p, '\n');
        size_t llen = nl ? (size_t)(nl - p) : strlen(p);
        while(llen > 0 && p[llen - 1] == '\r')
            llen--;

        char line[128];
        if(llen >= sizeof(line)) llen = sizeof(line) - 1;
        memcpy(line, p, llen);
        line[llen] = '\0';

        if(strncmp(line, "nick=", 5) == 0 && line[5] != '\0') {
            size_t nlen = strlen(line + 5);
            if(nlen > BITCHAT_MAX_NICKNAME) nlen = BITCHAT_MAX_NICKNAME;
            memcpy(out->nickname, line + 5, nlen);
            out->nickname[nlen] = '\0';
        } else if(strncmp(line, "ed_seed=", 8) == 0) {
            out->has_ed_seed = cfg_hex_to_bytes(line + 8, out->ed_seed, ED25519_SEED_SIZE);
        } else if(strncmp(line, "noise_priv=", 11) == 0) {
            out->has_noise_priv = cfg_hex_to_bytes(line + 11, out->noise_priv, X25519_KEY_SIZE);
        } else if(strncmp(line, "clock_offset=", 13) == 0) {
            const char* cp = line + 13;
            bool neg = false;
            if(*cp == '-') {
                neg = true;
                cp++;
            } else if(*cp == '+') {
                cp++;
            }
            int64_t val = 0;
            while(*cp >= '0' && *cp <= '9') {
                val = val * 10 + (*cp - '0');
                cp++;
            }
            out->clock_offset_ms = neg ? -val : val;
            out->has_clock_offset = true;
        } else if(strncmp(line, "alerts=", 7) == 0) {
            BitchatAlertMode parsed = BitchatAlertAll;
            if(alert_mode_parse(line + 7, &parsed)) {
                out->alert_mode = parsed;
            }
        } else if(strncmp(line, "preset=", 7) == 0) {
            presets_add_line(&out->cfg_presets, line + 7, strlen(line + 7));
        }

        if(!nl) break;
        p = nl + 1;
    }
}

static size_t config_format(
    const BitchatIdentity* id,
    int64_t clock_offset_ms,
    BitchatAlertMode alert_mode,
    char* out,
    size_t out_cap) {
    if(!id || !out || out_cap == 0) return 0;
    char ed_hex[ED25519_SEED_SIZE * 2 + 1];
    char noise_hex[X25519_KEY_SIZE * 2 + 1];
    cfg_bytes_to_hex(id->ed_seed, ED25519_SEED_SIZE, ed_hex);
    cfg_bytes_to_hex(id->noise_priv, X25519_KEY_SIZE, noise_hex);

    int n = snprintf(
        out,
        out_cap,
        "nick=%s\ned_seed=%s\nnoise_priv=%s\nclock_offset=%lld\nalerts=%s\n",
        id->nickname,
        ed_hex,
        noise_hex,
        (long long)clock_offset_ms,
        alert_mode_key(alert_mode));
    if(n <= 0) return 0;
    return ((size_t)n < out_cap) ? (size_t)n : (out_cap - 1);
}

static const BitchatConfigApi k_bitchat_config_api = {
    .size = sizeof(BitchatConfigApi),
    .presets_init_defaults = presets_init_defaults,
    .presets_parse_buffer = presets_parse_buffer,
    .config_parse = config_parse,
    .config_format = config_format,
};

static const FlipperAppPluginDescriptor k_bitchat_config_descriptor = {
    .appid = BITCHAT_CONFIG_PLUGIN_ID,
    .ep_api_version = BITCHAT_CONFIG_PLUGIN_API,
    .entry_point = &k_bitchat_config_api,
};

const FlipperAppPluginDescriptor* bitchat_config_plugin_ep(void) {
    return &k_bitchat_config_descriptor;
}
